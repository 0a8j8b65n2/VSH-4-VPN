package main

import (
	"bytes"
	"encoding/json"
	"errors"
	"net"
	"net/url"
	"strconv"
	"strings"
)

func decodeConfig(raw []byte) (map[string]any, error) {
	trimmed := bytes.TrimSpace(raw)
	if len(trimmed) == 0 {
		return nil, errors.New("пустой конфиг")
	}
	if trimmed[0] == '"' {
		var link string
		if err := json.Unmarshal(trimmed, &link); err != nil {
			return nil, errors.New("некорректный конфиг")
		}
		trimmed = []byte(strings.TrimSpace(link))
	}
	if len(trimmed) == 0 {
		return nil, errors.New("пустой конфиг")
	}
	if trimmed[0] != '{' {
		if strings.HasPrefix(strings.ToLower(string(trimmed)), "vless://") {
			return parseVlessLink(string(trimmed))
		}
		return nil, errors.New("конфиг должен быть JSON-объектом или ссылкой vless://")
	}
	return decodeObject(trimmed)
}

func parseVlessLink(link string) (map[string]any, error) {
	input := strings.TrimSpace(link)
	if !strings.HasPrefix(strings.ToLower(input), "vless://") {
		return nil, errors.New("ссылка должна начинаться с vless://")
	}
	body := input[8:]
	fragment := ""
	if hash := strings.IndexByte(body, '#'); hash >= 0 {
		fragment = body[hash+1:]
		body = body[:hash]
	}
	query := ""
	if mark := strings.IndexByte(body, '?'); mark >= 0 {
		query = body[mark+1:]
		body = body[:mark]
	}
	at := strings.LastIndexByte(body, '@')
	if at <= 0 {
		return nil, errors.New("в ссылке не найден UUID")
	}
	id, err := url.PathUnescape(body[:at])
	if err != nil {
		return nil, errors.New("некорректный UUID в ссылке")
	}
	id = strings.TrimSpace(id)
	if id == "" {
		return nil, errors.New("в ссылке не найден UUID")
	}
	hostPort := strings.TrimSpace(body[at+1:])
	hostPort = strings.TrimRight(hostPort, "/")
	if hostPort == "" {
		return nil, errors.New("в ссылке не указан адрес сервера")
	}
	host, portText, err := net.SplitHostPort(hostPort)
	if err != nil {
		if strings.HasPrefix(hostPort, "[") && strings.HasSuffix(hostPort, "]") {
			host = strings.Trim(hostPort, "[]")
			portText = "443"
		} else if strings.Contains(err.Error(), "missing port in address") {
			host = hostPort
			portText = "443"
		} else {
			return nil, errors.New("некорректный адрес или порт сервера")
		}
	}
	host, err = url.PathUnescape(strings.TrimSpace(host))
	if err != nil || host == "" {
		return nil, errors.New("некорректный адрес сервера")
	}
	port, err := strconv.Atoi(portText)
	if err != nil || port <= 0 || port > 65535 {
		return nil, errors.New("некорректный порт сервера")
	}

	params := map[string]string{}
	if query != "" {
		for _, pair := range strings.Split(query, "&") {
			if pair == "" {
				continue
			}
			key := pair
			value := ""
			if equal := strings.IndexByte(pair, '='); equal >= 0 {
				key = pair[:equal]
				value = pair[equal+1:]
			}
			key, err = url.PathUnescape(key)
			if err != nil {
				return nil, errors.New("некорректные параметры ссылки")
			}
			value, err = url.PathUnescape(value)
			if err != nil {
				return nil, errors.New("некорректные параметры ссылки")
			}
			params[strings.ToLower(key)] = value
		}
	}
	get := func(key, fallback string) string {
		if value, ok := params[key]; ok {
			return value
		}
		return fallback
	}

	network := strings.ToLower(get("type", "tcp"))
	switch network {
	case "websocket":
		network = "ws"
	case "splithttp":
		network = "xhttp"
	case "":
		network = "tcp"
	}
	security := strings.ToLower(get("security", "none"))
	flow := get("flow", "")
	sni := get("sni", "")
	fp := get("fp", "")
	pbk := get("pbk", "")
	sid := get("sid", "")
	spx := get("spx", "")
	headerType := strings.ToLower(get("headerType", ""))
	path := get("path", "")
	hostHeader := get("host", "")
	mode := get("mode", "")
	serviceName := get("serviceName", "")
	encryption := get("encryption", "none")
	if encryption == "" {
		encryption = "none"
	}

	if security == "reality" {
		if pbk == "" {
			return nil, errors.New("в ссылке REALITY не указан public key (pbk)")
		}
		if sni == "" {
			return nil, errors.New("в ссылке REALITY не указан SNI (sni)")
		}
	}

	stream := map[string]any{
		"network":  network,
		"security": security,
	}
	if security == "reality" {
		if fp == "" {
			fp = "firefox"
		}
		if spx == "" {
			spx = "/"
		}
		stream["realitySettings"] = map[string]any{
			"serverName":  sni,
			"fingerprint": fp,
			"publicKey":   pbk,
			"shortId":     sid,
			"spiderX":     spx,
		}
	} else if security == "tls" {
		tls := map[string]any{"serverName": hostOr(sni, host)}
		if fp != "" {
			tls["fingerprint"] = fp
		}
		insecure := get("allowInsecure", get("insecure", ""))
		if insecure == "1" || strings.EqualFold(insecure, "true") {
			tls["allowInsecure"] = true
		}
		if alpn := get("alpn", ""); alpn != "" {
			var list []string
			for _, item := range strings.Split(alpn, ",") {
				item = strings.TrimSpace(item)
				if item != "" {
					list = append(list, item)
				}
			}
			if len(list) > 0 {
				tls["alpn"] = list
			}
		}
		stream["tlsSettings"] = tls
	}

	switch network {
	case "tcp":
		if headerType != "" && headerType != "none" {
			stream["tcpSettings"] = map[string]any{
				"header": map[string]any{"type": headerType},
			}
		}
	case "ws":
		if path == "" {
			path = "/"
		}
		ws := map[string]any{"path": path}
		wsHost := hostOr(hostHeader, sni)
		if wsHost != "" {
			ws["headers"] = map[string]any{"Host": wsHost}
		}
		stream["wsSettings"] = ws
	case "grpc":
		grpc := map[string]any{}
		if serviceName != "" {
			grpc["serviceName"] = serviceName
		}
		if mode != "" {
			grpc["multiMode"] = mode == "multi"
		}
		stream["grpcSettings"] = grpc
	case "httpupgrade":
		if path == "" {
			path = "/"
		}
		upgrade := map[string]any{"path": path}
		upgradeHost := hostOr(hostHeader, sni)
		if upgradeHost != "" {
			upgrade["host"] = upgradeHost
		}
		stream["httpupgradeSettings"] = upgrade
	case "xhttp":
		if path == "" {
			path = "/"
		}
		xhttp := map[string]any{"path": path}
		xhttpHost := hostOr(hostHeader, sni)
		if xhttpHost != "" {
			xhttp["host"] = xhttpHost
		}
		if mode != "" {
			xhttp["mode"] = mode
		}
		stream["xhttpSettings"] = xhttp
	}

	remarks, err := url.PathUnescape(fragment)
	if err != nil {
		remarks = fragment
	}
	remarks = strings.TrimSpace(remarks)
	if remarks == "" {
		remarks = hostOr(sni, host)
	}

	proxy := map[string]any{
		"tag":      "proxy",
		"protocol": "vless",
		"settings": map[string]any{
			"vnext": []any{
				map[string]any{
					"address": host,
					"port":    port,
					"users": []any{
						map[string]any{
							"id":         id,
							"encryption": encryption,
							"flow":       flow,
						},
					},
				},
			},
		},
		"streamSettings": stream,
	}
	direct := map[string]any{
		"tag":      "direct",
		"protocol": "freedom",
		"settings": map[string]any{"domainStrategy": "UseIP"},
	}
	block := map[string]any{
		"tag":      "block",
		"protocol": "blackhole",
	}
	socks := map[string]any{
		"listen":   "127.0.0.1",
		"port":     10808,
		"protocol": "socks",
		"tag":      "socks",
		"settings": map[string]any{"auth": "noauth", "udp": true},
	}
	http := map[string]any{
		"listen":   "127.0.0.1",
		"port":     10809,
		"protocol": "http",
		"tag":      "http",
		"settings": map[string]any{"allowTransparent": false},
	}
	directRule := map[string]any{
		"type":        "field",
		"ip":          []any{"10.0.0.0/8", "172.16.0.0/12", "192.168.0.0/16", "127.0.0.0/8", "169.254.0.0/16", "::1/128", "fc00::/7", "fe80::/10"},
		"outboundTag": "direct",
	}
	proxyRule := map[string]any{
		"type":        "field",
		"network":     "tcp,udp",
		"outboundTag": "proxy",
	}
	return map[string]any{
		"inbounds": []any{socks, http},
		"outbounds": []any{
			proxy,
			direct,
			block,
		},
		"routing": map[string]any{
			"domainStrategy": "AsIs",
			"rules":          []any{directRule, proxyRule},
		},
		"log":     map[string]any{"loglevel": "Warning"},
		"remarks": remarks,
	}, nil
}

func hostOr(primary, fallback string) string {
	if strings.TrimSpace(primary) != "" {
		return primary
	}
	return fallback
}
