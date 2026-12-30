package main

import (
	"bufio"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"strings"
	"sync"
)

type Request struct {
	ID     int             `json:"id"`
	Method string          `json:"method"`
	Params json.RawMessage `json:"params"`
}

type Response struct {
	ID     int    `json:"id"`
	Result any    `json:"result,omitempty"`
	Error  string `json:"error,omitempty"`
}

type API struct {
	mu      sync.Mutex
	writeMu sync.Mutex
	out     io.Writer
	session *Session
	helper  *netHelperClient
}

func (a *API) write(resp Response) {
	data, err := json.Marshal(resp)
	if err != nil {
		data, _ = json.Marshal(Response{ID: resp.ID, Error: "failed to encode response"})
	}
	data = append(data, '\n')
	a.writeMu.Lock()
	_, _ = a.out.Write(data)
	a.writeMu.Unlock()
}

func (a *API) handle(method string, params json.RawMessage) (any, error) {
	switch method {
	case "hello":
		return map[string]any{
			"name":    "vshvpn-core",
			"version": "1.0.0",
			"engine":  "xray-core",
		}, nil
	case "connect":
		var p struct {
			Config      json.RawMessage   `json:"config"`
			Bridge      json.RawMessage   `json:"bridge"`
			Bridges     []json.RawMessage `json:"bridges"`
			AutoBridge  bool              `json:"auto_bridge"`
			System      bool              `json:"system"`
			TunFD       int               `json:"tun_fd"`
			TunFDSocket string            `json:"tun_fd_socket"`
			Bypass      []string          `json:"bypass_domains"`
		}
		if err := json.Unmarshal(params, &p); err != nil {
			return nil, errors.New("некорректные параметры подключения")
		}
		if len(p.Config) == 0 {
			return nil, errors.New("не передан конфиг")
		}
		tunFD := p.TunFD
		if tunFD <= 0 && p.TunFDSocket != "" {
			fd, err := receiveFD(p.TunFDSocket)
			if err != nil {
				return nil, fmt.Errorf("не удалось получить VPN fd: %v", err)
			}
			tunFD = fd
		}
		return a.connect(p.Config, p.Bridge, p.Bridges, p.AutoBridge, p.System, tunFD, p.Bypass)
	case "disconnect":
		a.disconnect()
		return map[string]any{"status": "disconnected"}, nil
	case "status":
		return a.status(), nil
	case "traffic":
		return a.traffic(), nil
	case "shutdown":
		a.disconnect()
		if a.helper != nil {
			a.helper.close()
		}
		return map[string]any{"status": "stopped"}, nil
	default:
		return nil, fmt.Errorf("неизвестный метод: %s", method)
	}
}

func (a *API) connect(raw, bridge json.RawMessage, bridges []json.RawMessage, autoBridge, system bool, tunFD int, bypass []string) (any, error) {
	a.disconnect()
	session, err := establishSession(raw, bridge, bridges, autoBridge, tunFD > 0, bypass)
	if err != nil {
		return nil, err
	}
	if tunFD > 0 {
		if err := startTunFD(session.socksPort, tunFD); err != nil {
			session.close()
			return nil, fmt.Errorf("VPN: %v", err)
		}
		session.system = true
		session.tunFD = tunFD
	} else if system {
		ips, err := serverIPv4s(session.server)
		if err != nil {
			session.close()
			return nil, fmt.Errorf("системный VPN: %v", err)
		}
		if session.bridgeServer != "" {
			bridgeIPs, err := serverIPv4s(session.bridgeServer)
			if err != nil {
				session.close()
				return nil, fmt.Errorf("системный VPN: мост: %v", err)
			}
			seen := map[string]bool{}
			for _, ip := range ips {
				seen[ip] = true
			}
			for _, ip := range bridgeIPs {
				if !seen[ip] {
					seen[ip] = true
					ips = append(ips, ip)
				}
			}
		}
		if err := a.helper.up(session.socksPort, ips, netTunName); err != nil {
			session.close()
			return nil, fmt.Errorf("системный VPN: %v", err)
		}
		session.system = true
	}
	a.mu.Lock()
	a.session = session
	a.mu.Unlock()
	res := session.info()
	res["status"] = "connected"
	return res, nil
}

func (a *API) disconnect() {
	a.mu.Lock()
	s := a.session
	a.session = nil
	a.mu.Unlock()
	if s != nil {
		if s.tunFD > 0 {
			stopTunFD()
		} else if s.system && a.helper != nil {
			_ = a.helper.down()
		}
		s.close()
	}
}

func (a *API) status() map[string]any {
	a.mu.Lock()
	s := a.session
	a.mu.Unlock()
	if s == nil {
		return map[string]any{"connected": false, "uplink": int64(0), "downlink": int64(0)}
	}
	res := s.info()
	res["connected"] = true
	res["uplink"] = s.counter("uplink")
	res["downlink"] = s.counter("downlink")
	return res
}

func (a *API) traffic() map[string]any {
	a.mu.Lock()
	s := a.session
	a.mu.Unlock()
	if s == nil {
		return map[string]any{"connected": false, "uplink": int64(0), "downlink": int64(0)}
	}
	return map[string]any{
		"connected": true,
		"uplink":    s.counter("uplink"),
		"downlink":  s.counter("downlink"),
	}
}

func main() {
	if len(os.Args) > 1 && os.Args[1] == "--net-helper" {
		runNetHelper()
		return
	}
	if len(os.Args) > 1 && os.Args[1] == "--tun-proxy" {
		fd := 0
		socks := 0
		for i := 2; i < len(os.Args)-1; i++ {
			switch os.Args[i] {
			case "--fd":
				fmt.Sscanf(os.Args[i+1], "%d", &fd)
			case "--socks":
				fmt.Sscanf(os.Args[i+1], "%d", &socks)
			}
		}
		if fd <= 0 || socks <= 0 {
			fmt.Fprintln(os.Stderr, "tun-proxy: bad args")
			os.Exit(2)
		}
		runTunProxy(fd, socks)
		return
	}
	protoOut := os.Stdout
	os.Stdout = os.Stderr

	api := &API{out: protoOut, helper: newNetHelperClient()}
	scanner := bufio.NewScanner(os.Stdin)
	scanner.Buffer(make([]byte, 0, 64*1024), 32*1024*1024)

	for scanner.Scan() {
		line := strings.TrimSpace(scanner.Text())
		if line == "" {
			continue
		}
		var req Request
		resp := Response{}
		if err := json.Unmarshal([]byte(line), &req); err != nil {
			resp.Error = "некорректный запрос: " + err.Error()
			api.write(resp)
			continue
		}
		resp.ID = req.ID
		result, err := api.handle(req.Method, req.Params)
		if err != nil {
			resp.Error = err.Error()
		} else {
			resp.Result = result
		}
		api.write(resp)
		if req.Method == "shutdown" {
			break
		}
	}
	api.disconnect()
	if api.helper != nil {
		api.helper.close()
	}
}
