package main

import (
	"bufio"
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"os"
	"os/exec"
	"os/signal"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/vishvananda/netlink"
	"github.com/xjasonlyu/tun2socks/v2/engine"
	"golang.org/x/sys/unix"
)

const (
	netTunName       = "vshvpn0"
	netTunAddress    = "198.18.0.1/30"
	netVPNTable      = 2022
	netRuleServer    = 32000
	netRuleMain      = 32001
	netRuleTunnel    = 32002
	netDNSChain      = "VSHVPN_DNS"
	netDNSTargetPort = 5353
)

type netUpParams struct {
	SocksPort int      `json:"socks_port"`
	ServerIPs []string `json:"server_ips"`
	TunName   string   `json:"tun_name"`
}

type netHelperState struct {
	mu            sync.Mutex
	active        bool
	engineStarted bool
	dns           *dnsProxy
	tunName       string
}

func runNetHelper() {
	if os.Geteuid() != 0 {
		fmt.Fprintln(os.Stderr, "vshvpn-core: сетевому помощнику нужны права администратора")
		os.Exit(1)
	}
	state := &netHelperState{tunName: netTunName}
	scanner := bufio.NewScanner(os.Stdin)
	scanner.Buffer(make([]byte, 0, 64*1024), 1024*1024)
	lines := make(chan string)
	go func() {
		for scanner.Scan() {
			lines <- scanner.Text()
		}
		close(lines)
	}()
	signals := make(chan os.Signal, 2)
	signal.Notify(signals, syscall.SIGINT, syscall.SIGTERM, syscall.SIGHUP)
	out := bufio.NewWriter(os.Stdout)
	write := func(resp Response) {
		data, err := json.Marshal(resp)
		if err != nil {
			data, _ = json.Marshal(Response{ID: resp.ID, Error: "ошибка сериализации ответа"})
		}
		data = append(data, '\n')
		_, _ = out.Write(data)
		_ = out.Flush()
	}
	for {
		select {
		case <-signals:
			state.cleanup()
			return
		case line, ok := <-lines:
			if !ok {
				state.cleanup()
				return
			}
			line = strings.TrimSpace(line)
			if line == "" {
				continue
			}
			var req Request
			resp := Response{}
			if err := json.Unmarshal([]byte(line), &req); err != nil {
				resp.Error = "некорректный запрос: " + err.Error()
				write(resp)
				continue
			}
			resp.ID = req.ID
			switch req.Method {
			case "ping":
				resp.Result = map[string]any{"status": "ok"}
			case "up":
				var p netUpParams
				if err := json.Unmarshal(req.Params, &p); err != nil {
					resp.Error = "некорректные параметры сети"
				} else if err := state.up(p); err != nil {
					resp.Error = err.Error()
				} else {
					resp.Result = map[string]any{
						"status":  "up",
						"tun":     state.tunName,
						"address": netTunAddress,
					}
				}
			case "down":
				state.down()
				resp.Result = map[string]any{"status": "down"}
			case "quit":
				state.cleanup()
				resp.Result = map[string]any{"status": "stopped"}
				write(resp)
				return
			default:
				resp.Error = "неизвестный метод: " + req.Method
			}
			write(resp)
		}
	}
}

func (h *netHelperState) up(params netUpParams) error {
	h.mu.Lock()
	defer h.mu.Unlock()
	if params.SocksPort <= 0 {
		return errors.New("не указан локальный SOCKS5-порт")
	}
	name := strings.TrimSpace(params.TunName)
	if name == "" {
		name = netTunName
	}
	if len(name) >= unix.IFNAMSIZ {
		return errors.New("слишком длинное имя TUN-интерфейса")
	}
	serverIPs := make([]net.IP, 0, len(params.ServerIPs))
	seen := map[string]bool{}
	for _, text := range params.ServerIPs {
		ip := net.ParseIP(strings.TrimSpace(text))
		if ip == nil {
			continue
		}
		ip4 := ip.To4()
		if ip4 == nil || seen[ip4.String()] {
			continue
		}
		seen[ip4.String()] = true
		serverIPs = append(serverIPs, ip4)
	}
	if len(serverIPs) == 0 {
		return errors.New("не удалось определить IPv4-адрес VPN-сервера")
	}
	h.cleanupLocked()
	h.tunName = name

	engine.Insert(&engine.Key{
		MTU:                      1500,
		Proxy:                    fmt.Sprintf("socks5://127.0.0.1:%d", params.SocksPort),
		Device:                   "tun://" + name,
		LogLevel:                 "error",
		UDPTimeout:               5 * time.Minute,
		TCPModerateReceiveBuffer: true,
	})
	engine.Start()
	h.engineStarted = true

	fail := func(err error) error {
		h.cleanupLocked()
		return err
	}

	var link netlink.Link
	var linkErr error
	for i := 0; i < 50; i++ {
		link, linkErr = netlink.LinkByName(name)
		if linkErr == nil {
			break
		}
		time.Sleep(20 * time.Millisecond)
	}
	if linkErr != nil {
		return fail(fmt.Errorf("TUN-интерфейс не создан: %w", linkErr))
	}
	if err := netlink.LinkSetUp(link); err != nil {
		return fail(fmt.Errorf("не удалось поднять TUN: %w", err))
	}
	addr, err := netlink.ParseAddr(netTunAddress)
	if err != nil {
		return fail(err)
	}
	if err := netlink.AddrReplace(link, addr); err != nil {
		return fail(fmt.Errorf("не удалось назначить адрес TUN: %w", err))
	}
	defaultRoute := &netlink.Route{
		LinkIndex: link.Attrs().Index,
		Scope:     netlink.SCOPE_LINK,
		Table:     netVPNTable,
		Dst:       &net.IPNet{IP: net.IP{0, 0, 0, 0}, Mask: net.CIDRMask(0, 32)},
		Priority:  10,
	}
	if err := netlink.RouteReplace(defaultRoute); err != nil {
		return fail(fmt.Errorf("не удалось добавить маршрут в туннель: %w", err))
	}
	for _, ip := range serverIPs {
		rule := netlink.NewRule()
		rule.Family = unix.AF_INET
		rule.Priority = netRuleServer
		rule.Table = unix.RT_TABLE_MAIN
		rule.Dst = &net.IPNet{IP: ip, Mask: net.CIDRMask(32, 32)}
		if err := netlink.RuleAdd(rule); err != nil {
			return fail(fmt.Errorf("не удалось добавить правило для сервера: %w", err))
		}
	}
	mainRule := netlink.NewRule()
	mainRule.Family = unix.AF_INET
	mainRule.Priority = netRuleMain
	mainRule.Table = unix.RT_TABLE_MAIN
	mainRule.SuppressPrefixlen = 0
	if err := netlink.RuleAdd(mainRule); err != nil {
		return fail(fmt.Errorf("не удалось добавить локальное правило: %w", err))
	}
	tunnelRule := netlink.NewRule()
	tunnelRule.Family = unix.AF_INET
	tunnelRule.Priority = netRuleTunnel
	tunnelRule.Table = netVPNTable
	if err := netlink.RuleAdd(tunnelRule); err != nil {
		return fail(fmt.Errorf("не удалось добавить правило туннеля: %w", err))
	}

	proxy, err := startDNSProxy(params.SocksPort)
	if err != nil {
		return fail(fmt.Errorf("не удалось запустить DNS-прокси: %w", err))
	}
	h.dns = proxy
	if err := setupDNSRedirect(); err != nil {
		return fail(err)
	}

	h.active = true
	return nil
}

func (h *netHelperState) down() {
	h.mu.Lock()
	defer h.mu.Unlock()
	h.cleanupLocked()
}

func (h *netHelperState) cleanup() {
	h.mu.Lock()
	defer h.mu.Unlock()
	h.cleanupLocked()
}

func (h *netHelperState) cleanupLocked() {
	removeDNSRedirect()
	rules, err := netlink.RuleList(unix.AF_INET)
	if err == nil {
		for i := range rules {
			rule := rules[i]
			if rule.Priority >= netRuleServer && rule.Priority <= netRuleTunnel {
				_ = netlink.RuleDel(&rule)
			}
		}
	}
	if h.dns != nil {
		h.dns.stop()
		h.dns = nil
	}
	if h.engineStarted {
		engine.Stop()
		h.engineStarted = false
	}
	if link, err := netlink.LinkByName(h.tunName); err == nil {
		_ = netlink.LinkDel(link)
	}
	_ = netlink.RouteDel(&netlink.Route{
		Table: netVPNTable,
		Dst:   &net.IPNet{IP: net.IP{0, 0, 0, 0}, Mask: net.CIDRMask(0, 32)},
	})
	h.active = false
}

func runIptables(args ...string) error {
	cmd := exec.Command("iptables", append([]string{"-w"}, args...)...)
	var stderr strings.Builder
	cmd.Stderr = &stderr
	if err := cmd.Run(); err != nil {
		text := strings.TrimSpace(stderr.String())
		if text == "" {
			text = err.Error()
		}
		return errors.New(text)
	}
	return nil
}

func setupDNSRedirect() error {
	_ = runIptables("-t", "nat", "-D", "OUTPUT", "-j", netDNSChain)
	_ = runIptables("-t", "nat", "-F", netDNSChain)
	if err := runIptables("-t", "nat", "-N", netDNSChain); err != nil {
		_ = runIptables("-t", "nat", "-F", netDNSChain)
	}
	target := strconv.Itoa(netDNSTargetPort)
	if err := runIptables("-t", "nat", "-A", netDNSChain, "-p", "udp", "--dport", "53", "-j", "REDIRECT", "--to-ports", target); err != nil {
		removeDNSRedirect()
		return fmt.Errorf("не удалось перенаправить DNS UDP: %w", err)
	}
	if err := runIptables("-t", "nat", "-A", netDNSChain, "-p", "tcp", "--dport", "53", "-j", "REDIRECT", "--to-ports", target); err != nil {
		removeDNSRedirect()
		return fmt.Errorf("не удалось перенаправить DNS TCP: %w", err)
	}
	if err := runIptables("-t", "nat", "-I", "OUTPUT", "1", "-j", netDNSChain); err != nil {
		removeDNSRedirect()
		return fmt.Errorf("не удалось включить перенаправление DNS: %w", err)
	}
	return nil
}

func removeDNSRedirect() {
	_ = runIptables("-t", "nat", "-D", "OUTPUT", "-j", netDNSChain)
	_ = runIptables("-t", "nat", "-F", netDNSChain)
	_ = runIptables("-t", "nat", "-X", netDNSChain)
}
