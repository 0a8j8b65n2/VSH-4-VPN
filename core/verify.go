package main

import (
	"context"
	"fmt"
	"io"
	"net"
	"net/http"
	"os"
	"strings"
	"time"

	"golang.org/x/net/proxy"
)

type verifyTarget struct {
	url  string
	want int
}

var verifyTargets = []verifyTarget{
	{url: "https://api.ipify.org/", want: http.StatusOK},
	{url: "https://www.gstatic.com/generate_204", want: http.StatusNoContent},
	{url: "https://cp.cloudflare.com/generate_204", want: http.StatusNoContent},
}

func tunnelRejected(logPath string) bool {
	if logPath == "" {
		return false
	}
	data, err := os.ReadFile(logPath)
	if err != nil {
		return false
	}
	text := string(data)
	return strings.Contains(text, "REALITY: processed invalid connection") ||
		strings.Contains(text, "received real certificate")
}

func verifyTunnel(socksPort int, logPath string) (string, error) {
	dialer, err := proxy.SOCKS5("tcp", fmt.Sprintf("127.0.0.1:%d", socksPort), nil,
		&net.Dialer{Timeout: 3 * time.Second})
	if err != nil {
		return "", err
	}
	transport := &http.Transport{
		Proxy: nil,
		DialContext: func(ctx context.Context, network, address string) (net.Conn, error) {
			if cd, ok := dialer.(proxy.ContextDialer); ok {
				return cd.DialContext(ctx, network, address)
			}
			return dialer.Dial(network, address)
		},
		TLSHandshakeTimeout:   4 * time.Second,
		ResponseHeaderTimeout: 4 * time.Second,
		DisableKeepAlives:     true,
		ForceAttemptHTTP2:     false,
	}
	defer transport.CloseIdleConnections()
	client := &http.Client{Transport: transport, Timeout: 5 * time.Second}

	var lastErr error
	for _, target := range verifyTargets {
		req, err := http.NewRequest(http.MethodGet, target.url, nil)
		if err != nil {
			lastErr = err
			continue
		}
		req.Header.Set("User-Agent", "Mozilla/5.0")
		resp, err := client.Do(req)
		if err != nil {
			lastErr = err
			if tunnelRejected(logPath) {
				return "", err
			}
			continue
		}
		body, _ := io.ReadAll(io.LimitReader(resp.Body, 128))
		_ = resp.Body.Close()
		if resp.StatusCode != target.want {
			lastErr = fmt.Errorf("HTTP %d от %s", resp.StatusCode, target.url)
			continue
		}
		text := strings.TrimSpace(string(body))
		if target.url == "https://api.ipify.org/" && net.ParseIP(text) != nil {
			return text, nil
		}
		return "", nil
	}
	if lastErr == nil {
		lastErr = fmt.Errorf("нет ответа")
	}
	return "", lastErr
}

func friendlyFailure(s *Session, verifyErr error) string {
	reason := ""
	raw := ""
	if s != nil && s.logPath != "" {
		if data, err := os.ReadFile(s.logPath); err == nil {
			lines := strings.Split(string(data), "\n")
			for i := len(lines) - 1; i >= 0; i-- {
				line := strings.TrimSpace(lines[i])
				if line == "" {
					continue
				}
				lower := strings.ToLower(line)
				switch {
				case strings.Contains(line, "REALITY: processed invalid connection"),
					strings.Contains(line, "received real certificate"):
					return "сервер отклонил REALITY-аутентификацию (ключ, shortId или SNI не подходят)"
				case strings.Contains(lower, "context deadline exceeded"),
					strings.Contains(lower, "i/o timeout"),
					strings.Contains(lower, "timeout"):
					if reason == "" {
						reason = "сервер не отвечает (таймаут)"
					}
				case strings.Contains(lower, "connection refused"):
					if reason == "" {
						reason = "сервер отклонил подключение"
					}
				case strings.Contains(lower, "no route to host"):
					if reason == "" {
						reason = "нет маршрута до сервера"
					}
				case strings.Contains(lower, "network is unreachable"):
					if reason == "" {
						reason = "сеть недоступна"
					}
				case strings.Contains(lower, "failed to process outbound traffic"),
					strings.Contains(lower, "failed to find an available destination"),
					strings.Contains(lower, "reality"):
					if reason == "" && raw == "" {
						raw = line
					}
				}
			}
		}
	}
	if reason != "" {
		return reason
	}
	if raw != "" {
		if idx := strings.Index(raw, "REALITY:"); idx >= 0 {
			return "ошибка REALITY: " + strings.TrimSpace(raw[idx+8:])
		}
		return "ошибка туннеля"
	}
	if verifyErr != nil {
		text := verifyErr.Error()
		if len(text) > 160 {
			text = text[:160]
		}
		return "туннель не отвечает: " + text
	}
	return "туннель не отвечает"
}
