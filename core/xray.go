package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"net"
	"os"
	"strconv"
	"strings"
	"sync"
	"time"

	"github.com/xtls/xray-core/core"
	"github.com/xtls/xray-core/features/stats"
	_ "github.com/xtls/xray-core/main/distro/all"
)

type Session struct {
	mu           sync.Mutex
	instance     *core.Instance
	stats        stats.Manager
	outboundTag  string
	socksPort    int
	httpPort     int
	mixedPort    int
	server       string
	bridgeServer string
	exitIP       string
	logPath      string
	protocol     string
	network      string
	security     string
	system       bool
	tunFD        int
}

func (s *Session) close() {
	s.mu.Lock()
	inst := s.instance
	logPath := s.logPath
	s.instance = nil
	s.stats = nil
	s.logPath = ""
	s.mu.Unlock()
	if inst != nil {
		_ = inst.Close()
	}
	if logPath != "" {
		_ = os.Remove(logPath)
	}
}

func (s *Session) resetTraffic() {
	s.mu.Lock()
	manager := s.stats
	tag := s.outboundTag
	s.mu.Unlock()
	if manager == nil || tag == "" {
		return
	}
	for _, direction := range []string{"uplink", "downlink"} {
		if counter := manager.GetCounter("outbound>>>" + tag + ">>>traffic>>>" + direction); counter != nil {
			counter.Set(0)
		}
	}
}

func (s *Session) info() map[string]any {
	return map[string]any{
		"socks_port":    s.socksPort,
		"http_port":     s.httpPort,
		"mixed_port":    s.mixedPort,
		"outbound_tag":  s.outboundTag,
		"server":        s.server,
		"bridge_server": s.bridgeServer,
		"exit_ip":       s.exitIP,
		"protocol":      s.protocol,
		"network":       s.network,
		"security":      s.security,
		"system":        s.system,
		"tun":           netTunName,
	}
}

func serverIPv4s(address string) ([]string, error) {
	host, _, err := net.SplitHostPort(address)
	if err != nil {
		host = address
	}
	host = strings.Trim(host, "[]")
	if ip := net.ParseIP(host); ip != nil {
		if v4 := ip.To4(); v4 != nil {
			return []string{v4.String()}, nil
		}
		return nil, errors.New("сервер использует IPv6, системный VPN поддерживает только IPv4")
	}
	ips, err := net.LookupIP(host)
	if err != nil {
		return nil, fmt.Errorf("не удалось определить IP сервера %s: %v", host, err)
	}
	seen := map[string]bool{}
	var result []string
	for _, ip := range ips {
		if v4 := ip.To4(); v4 != nil {
			text := v4.String()
			if !seen[text] {
				seen[text] = true
				result = append(result, text)
			}
		}
	}
	if len(result) == 0 {
		return nil, errors.New("у сервера нет IPv4-адреса")
	}
	return result, nil
}

func (s *Session) counter(direction string) int64 {
	s.mu.Lock()
	manager := s.stats
	tag := s.outboundTag
	s.mu.Unlock()
	if manager == nil || tag == "" {
		return 0
	}
	name := "outbound>>>" + tag + ">>>traffic>>>" + direction
	counter := manager.GetCounter(name)
	if counter == nil {
		return 0
	}
	return counter.Value()
}

func decodeObject(raw []byte) (map[string]any, error) {
	decoder := json.NewDecoder(bytes.NewReader(raw))
	decoder.UseNumber()
	var obj map[string]any
	if err := decoder.Decode(&obj); err != nil {
		return nil, errors.New("некорректный JSON конфига: " + err.Error())
	}
	if obj == nil {
		return nil, errors.New("конфиг должен быть JSON-объектом")
	}
	return obj, nil
}

func mapField(obj map[string]any, key string) map[string]any {
	if v, ok := obj[key].(map[string]any); ok {
		return v
	}
	m := map[string]any{}
	obj[key] = m
	return m
}

func stringField(obj map[string]any, key string) string {
	if v, ok := obj[key].(string); ok {
		return v
	}
	return ""
}

func intField(obj map[string]any, key string) int {
	switch v := obj[key].(type) {
	case json.Number:
		n, err := v.Int64()
		if err == nil {
			return int(n)
		}
	case float64:
		return int(v)
	case int:
		return v
	}
	return 0
}

func portFree(port int, used map[int]bool) bool {
	if port <= 0 || used[port] {
		return false
	}
	ln, err := net.Listen("tcp", fmt.Sprintf("127.0.0.1:%d", port))
	if err != nil {
		return false
	}
	_ = ln.Close()
	return true
}

func freePort(used map[int]bool) (int, error) {
	for attempt := 0; attempt < 32; attempt++ {
		ln, err := net.Listen("tcp", "127.0.0.1:0")
		if err != nil {
			return 0, err
		}
		port := ln.Addr().(*net.TCPAddr).Port
		_ = ln.Close()
		if !used[port] {
			return port, nil
		}
	}
	return 0, errors.New("не удалось подобрать свободный локальный порт")
}

func prepareInbounds(cfg map[string]any) (socksPort, httpPort, mixedPort int, err error) {
	inbounds, _ := cfg["inbounds"].([]any)
	used := map[int]bool{}

	hasLocal := false
	for _, item := range inbounds {
		inbound, ok := item.(map[string]any)
		if !ok {
			continue
		}
		protocol := strings.ToLower(stringField(inbound, "protocol"))
		if protocol != "socks" && protocol != "http" && protocol != "mixed" {
			continue
		}
		hasLocal = true
		inbound["listen"] = "127.0.0.1"
		original := intField(inbound, "port")
		port := original
		if !portFree(port, used) {
			port, err = freePort(used)
			if err != nil {
				return 0, 0, 0, err
			}
		}
		used[port] = true
		inbound["port"] = port
		switch {
		case protocol == "socks" && socksPort == 0:
			socksPort = port
		case protocol == "http" && httpPort == 0:
			httpPort = port
		case protocol == "mixed" && mixedPort == 0:
			mixedPort = port
		}
	}

	if !hasLocal {
		socksPort, err = freePort(used)
		if err != nil {
			return 0, 0, 0, err
		}
		used[socksPort] = true
		httpPort, err = freePort(used)
		if err != nil {
			return 0, 0, 0, err
		}
		used[httpPort] = true
		inbounds = append(inbounds,
			map[string]any{
				"tag":      "socks",
				"listen":   "127.0.0.1",
				"port":     socksPort,
				"protocol": "socks",
				"settings": map[string]any{"auth": "noauth", "udp": true},
			},
			map[string]any{
				"tag":      "http",
				"listen":   "127.0.0.1",
				"port":     httpPort,
				"protocol": "http",
				"settings": map[string]any{"allowTransparent": false},
			},
		)
		cfg["inbounds"] = inbounds
	}

	if socksPort == 0 && mixedPort != 0 {
		socksPort = mixedPort
	}
	if httpPort == 0 && mixedPort != 0 {
		httpPort = mixedPort
	}
	if socksPort == 0 {
		socksPort, err = freePort(used)
		if err != nil {
			return 0, 0, 0, err
		}
		used[socksPort] = true
		inbounds = append(inbounds, map[string]any{
			"tag":      "socks",
			"listen":   "127.0.0.1",
			"port":     socksPort,
			"protocol": "socks",
			"settings": map[string]any{"auth": "noauth", "udp": true},
		})
		cfg["inbounds"] = inbounds
	}
	if socksPort == 0 && httpPort == 0 && mixedPort == 0 {
		return 0, 0, 0, errors.New("в конфиге нет локальных inbounds (socks/http/mixed)")
	}
	return socksPort, httpPort, mixedPort, nil
}

func prepareOutbound(cfg map[string]any) (tag, protocol, network, security, server string, err error) {
	outbounds, ok := cfg["outbounds"].([]any)
	if !ok || len(outbounds) == 0 {
		return "", "", "", "", "", errors.New("в конфиге нет outbounds")
	}

	var chosen map[string]any
	var chosenIndex int = -1
	for i, item := range outbounds {
		outbound, ok := item.(map[string]any)
		if !ok {
			continue
		}
		proto := strings.ToLower(stringField(outbound, "protocol"))
		if proto == "" || proto == "freedom" || proto == "blackhole" || proto == "dns" || proto == "loopback" {
			continue
		}
		if stringField(outbound, "tag") == "proxy" {
			chosen = outbound
			chosenIndex = i
			break
		}
		if chosen == nil {
			chosen = outbound
			chosenIndex = i
		}
	}
	if chosen == nil {
		return "", "", "", "", "", errors.New("в конфиге не найден проксирующий outbound")
	}

	protocol = strings.ToLower(stringField(chosen, "protocol"))
	tag = stringField(chosen, "tag")
	if tag == "" {
		tag = "proxy"
		chosen["tag"] = tag
	}
	outbounds[chosenIndex] = chosen

	settings, _ := chosen["settings"].(map[string]any)
	var addressHolder map[string]any
	if settings != nil {
		if vnext, ok := settings["vnext"].([]any); ok && len(vnext) > 0 {
			if first, ok := vnext[0].(map[string]any); ok {
				addr := stringField(first, "address")
				port := intField(first, "port")
				if addr != "" {
					server = net.JoinHostPort(addr, strconv.Itoa(port))
					addressHolder = first
				}
			}
		}
		if server == "" {
			if servers, ok := settings["servers"].([]any); ok && len(servers) > 0 {
				if first, ok := servers[0].(map[string]any); ok {
					addr := stringField(first, "address")
					port := intField(first, "port")
					if addr != "" {
						server = net.JoinHostPort(addr, strconv.Itoa(port))
						addressHolder = first
					}
				}
			}
		}
		if server == "" {
			addr := stringField(settings, "address")
			port := intField(settings, "port")
			if addr != "" && port != 0 {
				server = net.JoinHostPort(addr, strconv.Itoa(port))
				addressHolder = settings
			}
		}
	}
	if addressHolder != nil {
		host, portText, splitErr := net.SplitHostPort(server)
		if splitErr == nil && net.ParseIP(host) == nil {
			ips, lookupErr := net.LookupIP(host)
			if lookupErr != nil {
				return "", "", "", "", "", fmt.Errorf("не удалось определить IP сервера %s: %v", host, lookupErr)
			}
			var picked net.IP
			for _, ip := range ips {
				if v4 := ip.To4(); v4 != nil {
					picked = v4
					break
				}
			}
			if picked == nil {
				for _, ip := range ips {
					if ip.To4() == nil {
						picked = ip
						break
					}
				}
			}
			if picked == nil {
				return "", "", "", "", "", fmt.Errorf("не удалось определить IP сервера %s", host)
			}
			addressHolder["address"] = picked.String()
			server = net.JoinHostPort(picked.String(), portText)
		}
	}

	if stream, ok := chosen["streamSettings"].(map[string]any); ok {
		network = strings.ToLower(stringField(stream, "network"))
		security = strings.ToLower(stringField(stream, "security"))
	}
	if network == "" {
		network = "tcp"
	}
	if security == "" {
		security = "none"
	}
	return tag, protocol, network, security, server, nil
}

const bridgeOutboundTag = "vsh_bridge"

func findOutboundByTag(cfg map[string]any, tag string) map[string]any {
	outbounds, _ := cfg["outbounds"].([]any)
	for _, item := range outbounds {
		outbound, ok := item.(map[string]any)
		if !ok {
			continue
		}
		if stringField(outbound, "tag") == tag {
			return outbound
		}
	}
	return nil
}

func prepareBridgeOutbound(raw []byte) (map[string]any, string, error) {
	cfg, err := decodeConfig(raw)
	if err != nil {
		return nil, "", err
	}
	tag, _, _, _, server, err := prepareOutbound(cfg)
	if err != nil {
		return nil, "", err
	}
	outbound := findOutboundByTag(cfg, tag)
	if outbound == nil {
		return nil, "", errors.New("в конфиге моста не найден проксирующий outbound")
	}
	outbound["tag"] = bridgeOutboundTag
	if stream, ok := outbound["streamSettings"].(map[string]any); ok {
		if sockopt, ok := stream["sockopt"].(map[string]any); ok {
			delete(sockopt, "dialerProxy")
		}
	}
	return outbound, server, nil
}

func probeTCP(address string, timeout time.Duration) bool {
	conn, err := net.DialTimeout("tcp", address, timeout)
	if err != nil {
		return false
	}
	_ = conn.Close()
	return true
}

type connAttempt struct {
	outbound map[string]any
	server   string
}

func (a connAttempt) label() string {
	if a.server == "" {
		return "напрямую"
	}
	return "через мост " + a.server
}

func buildAttempts(targetServer string, bridgeRaw json.RawMessage, candidates []json.RawMessage, autoBridge bool) ([]connAttempt, error) {
	if len(bytes.TrimSpace(bridgeRaw)) > 0 {
		outbound, server, err := prepareBridgeOutbound(bridgeRaw)
		if err != nil {
			return nil, fmt.Errorf("мост: %v", err)
		}
		if server == targetServer {
			return nil, errors.New("мост не может совпадать с целевым сервером")
		}
		return []connAttempt{{outbound: outbound, server: server}}, nil
	}
	if !autoBridge {
		return []connAttempt{{}}, nil
	}

	var attempts []connAttempt
	directReachable := probeTCP(targetServer, 1200*time.Millisecond)
	if directReachable {
		attempts = append(attempts, connAttempt{})
	}
	seen := map[string]bool{}
	for _, raw := range candidates {
		if len(bytes.TrimSpace(raw)) == 0 {
			continue
		}
		outbound, server, err := prepareBridgeOutbound(raw)
		if err != nil || server == targetServer || seen[server] {
			continue
		}
		seen[server] = true
		if probeTCP(server, 1200*time.Millisecond) {
			attempts = append(attempts, connAttempt{outbound: outbound, server: server})
		}
	}
	if len(attempts) == 0 {
		attempts = append(attempts, connAttempt{})
	}
	return attempts, nil
}

func establishSession(raw, bridgeRaw json.RawMessage, bridges []json.RawMessage, autoBridge bool, skipVerify bool, bypass []string) (*Session, error) {
	cfg, err := decodeConfig(raw)
	if err != nil {
		return nil, err
	}
	_, _, _, _, targetServer, err := prepareOutbound(cfg)
	if err != nil {
		return nil, err
	}
	attempts, err := buildAttempts(targetServer, bridgeRaw, bridges, autoBridge)
	if err != nil {
		return nil, err
	}

	var failures []string
	for _, attempt := range attempts {
		session, startErr := startSession(raw, attempt.outbound, attempt.server, bypass)
		if startErr != nil {
			if len(attempts) == 1 {
				return nil, startErr
			}
			failures = append(failures, attempt.label()+": "+startErr.Error())
			continue
		}
		if skipVerify {
			session.resetTraffic()
			return session, nil
		}
		exitIP, verifyErr := verifyTunnel(session.socksPort, session.logPath)
		if verifyErr == nil {
			session.exitIP = exitIP
			session.resetTraffic()
			return session, nil
		}
		detail := friendlyFailure(session, verifyErr)
		session.close()
		if len(attempts) == 1 {
			if attempt.server == "" {
				return nil, errors.New("не удалось подключиться: " + detail)
			}
			return nil, errors.New("не удалось подключиться " + attempt.label() + ": " + detail)
		}
		failures = append(failures, attempt.label()+": "+detail)
	}
	if len(failures) > 2 {
		failures = failures[len(failures)-2:]
	}
	return nil, errors.New("не удалось установить соединение. " + strings.Join(failures, "; "))
}

func attachBridge(cfg map[string]any, targetTag string, bridgeOutbound map[string]any) error {
	target := findOutboundByTag(cfg, targetTag)
	if target == nil {
		return errors.New("в конфиге не найден целевой outbound")
	}
	stream, ok := target["streamSettings"].(map[string]any)
	if !ok {
		stream = map[string]any{}
		target["streamSettings"] = stream
	}
	sockopt, ok := stream["sockopt"].(map[string]any)
	if !ok {
		sockopt = map[string]any{}
		stream["sockopt"] = sockopt
	}
	sockopt["dialerProxy"] = bridgeOutboundTag
	outbounds, _ := cfg["outbounds"].([]any)
	cfg["outbounds"] = append(outbounds, bridgeOutbound)
	return nil
}

func injectStats(cfg map[string]any) {
	statsCfg, ok := cfg["stats"].(map[string]any)
	if !ok {
		statsCfg = map[string]any{}
		cfg["stats"] = statsCfg
	}
	policy, ok := cfg["policy"].(map[string]any)
	if !ok {
		policy = map[string]any{}
		cfg["policy"] = policy
	}
	system, ok := policy["system"].(map[string]any)
	if !ok {
		system = map[string]any{}
		policy["system"] = system
	}
	system["statsOutboundUplink"] = true
	system["statsOutboundDownlink"] = true
}

func normalizeBypassDomain(v string) string {
	v = strings.TrimSpace(strings.ToLower(v))
	v = strings.TrimPrefix(v, "https://")
	v = strings.TrimPrefix(v, "http://")
	v = strings.TrimPrefix(v, "*.")
	v = strings.Trim(v, "/")
	if v == "" {
		return ""
	}
	if strings.Contains(v, "/") {
		v = strings.SplitN(v, "/", 2)[0]
	}
	if strings.Contains(v, ":") {
		host, _, err := net.SplitHostPort(v)
		if err == nil && host != "" {
			v = host
		}
	}
	v = strings.TrimSpace(v)
	if v == "" {
		return ""
	}
	if net.ParseIP(v) != nil {
		return v
	}
	return "domain:" + v
}

func injectBypass(cfg map[string]any, domains []string) {
	clean := make([]string, 0, len(domains))
	seen := map[string]bool{}
	for _, d := range domains {
		n := normalizeBypassDomain(d)
		if n == "" || seen[n] {
			continue
		}
		seen[n] = true
		clean = append(clean, n)
	}
	if len(clean) == 0 {
		return
	}

	outbounds, _ := cfg["outbounds"].([]any)
	hasDirect := false
	for _, item := range outbounds {
		o, ok := item.(map[string]any)
		if !ok {
			continue
		}
		if strings.ToLower(stringField(o, "tag")) == "direct" {
			hasDirect = true
			break
		}
	}
	if !hasDirect {
		outbounds = append(outbounds, map[string]any{
			"tag":      "direct",
			"protocol": "freedom",
			"settings": map[string]any{"domainStrategy": "UseIP"},
		})
		cfg["outbounds"] = outbounds
	}

	routing, ok := cfg["routing"].(map[string]any)
	if !ok {
		routing = map[string]any{}
		cfg["routing"] = routing
	}
	rules, _ := routing["rules"].([]any)

	domainValues := []any{}
	ipValues := []any{}
	for _, v := range clean {
		if net.ParseIP(v) != nil {
			ipValues = append(ipValues, v)
		} else {
			domainValues = append(domainValues, v)
		}
	}
	newRules := make([]any, 0, len(rules)+2)
	if len(domainValues) > 0 {
		newRules = append(newRules, map[string]any{
			"type":        "field",
			"domain":      domainValues,
			"outboundTag": "direct",
		})
	}
	if len(ipValues) > 0 {
		newRules = append(newRules, map[string]any{
			"type":        "field",
			"ip":          ipValues,
			"outboundTag": "direct",
		})
	}
	newRules = append(newRules, rules...)
	routing["rules"] = newRules
}

func waitForPort(port int, timeout time.Duration) bool {
	if port == 0 {
		return true
	}
	deadline := time.Now().Add(timeout)
	for time.Now().Before(deadline) {
		conn, err := net.DialTimeout("tcp", fmt.Sprintf("127.0.0.1:%d", port), 150*time.Millisecond)
		if err == nil {
			_ = conn.Close()
			return true
		}
		time.Sleep(40 * time.Millisecond)
	}
	return false
}

func startSession(raw []byte, bridgeOutbound map[string]any, bridgeServer string, bypass []string) (*Session, error) {
	cfg, err := decodeConfig(raw)
	if err != nil {
		return nil, err
	}

	socksPort, httpPort, mixedPort, err := prepareInbounds(cfg)
	if err != nil {
		return nil, err
	}
	tag, protocol, network, security, server, err := prepareOutbound(cfg)
	if err != nil {
		return nil, err
	}
	if bridgeOutbound != nil {
		if err := attachBridge(cfg, tag, bridgeOutbound); err != nil {
			return nil, err
		}
	} else {
		bridgeServer = ""
	}
	logFile, err := os.CreateTemp("", "vshvpn-xray-*.log")
	if err != nil {
		return nil, errors.New("не удалось создать журнал Xray")
	}
	logPath := logFile.Name()
	_ = logFile.Close()
	logCfg, ok := cfg["log"].(map[string]any)
	if !ok {
		logCfg = map[string]any{}
		cfg["log"] = logCfg
	}
	logCfg["loglevel"] = "info"
	logCfg["error"] = logPath
	injectBypass(cfg, bypass)
	injectStats(cfg)

	payload, err := json.Marshal(cfg)
	if err != nil {
		_ = os.Remove(logPath)
		return nil, errors.New("не удалось собрать конфиг: " + err.Error())
	}
	instance, err := core.StartInstance("json", payload)
	if err != nil {
		_ = os.Remove(logPath)
		return nil, errors.New("ошибка запуска Xray: " + err.Error())
	}

	checkPort := socksPort
	if checkPort == 0 {
		checkPort = mixedPort
	}
	if checkPort == 0 {
		checkPort = httpPort
	}
	if !waitForPort(checkPort, 3*time.Second) {
		_ = instance.Close()
		_ = os.Remove(logPath)
		return nil, errors.New("локальный прокси не запустился")
	}

	var manager stats.Manager
	if feature := instance.GetFeature(stats.ManagerType()); feature != nil {
		if sm, ok := feature.(stats.Manager); ok {
			manager = sm
		}
	}

	return &Session{
		instance:     instance,
		stats:        manager,
		outboundTag:  tag,
		socksPort:    socksPort,
		httpPort:     httpPort,
		mixedPort:    mixedPort,
		server:       server,
		bridgeServer: bridgeServer,
		logPath:      logPath,
		protocol:     protocol,
		network:      network,
		security:     security,
	}, nil
}
