package main

import (
	"encoding/binary"
	"errors"
	"fmt"
	"io"
	"net"
	"sync"
	"time"
)

const (
	dnsListenAddr = "127.0.0.1:5353"
)

var dnsUpstreams = []string{"1.1.1.1:53", "8.8.8.8:53"}

type dnsProxy struct {
	udp       *net.UDPConn
	tcp       net.Listener
	socksPort int
	once      sync.Once
	wg        sync.WaitGroup
}

func startDNSProxy(socksPort int) (*dnsProxy, error) {
	if socksPort <= 0 {
		return nil, errors.New("некорректный порт локального SOCKS5")
	}
	udpAddr, err := net.ResolveUDPAddr("udp4", dnsListenAddr)
	if err != nil {
		return nil, err
	}
	udpConn, err := net.ListenUDP("udp4", udpAddr)
	if err != nil {
		return nil, fmt.Errorf("DNS UDP: %w", err)
	}
	tcpLn, err := net.Listen("tcp4", dnsListenAddr)
	if err != nil {
		_ = udpConn.Close()
		return nil, fmt.Errorf("DNS TCP: %w", err)
	}
	p := &dnsProxy{udp: udpConn, tcp: tcpLn, socksPort: socksPort}
	p.wg.Add(2)
	go p.serveUDP()
	go p.serveTCP()
	return p, nil
}

func (p *dnsProxy) stop() {
	p.once.Do(func() {
		_ = p.udp.Close()
		_ = p.tcp.Close()
	})
	p.wg.Wait()
}

func (p *dnsProxy) serveUDP() {
	defer p.wg.Done()
	buf := make([]byte, 65535)
	for {
		n, addr, err := p.udp.ReadFromUDP(buf)
		if err != nil {
			return
		}
		query := append([]byte(nil), buf[:n]...)
		go func(q []byte, client *net.UDPAddr) {
			resp, err := p.resolve(q)
			if err != nil || len(resp) < 12 {
				resp = dnsFailure(q)
			}
			_, _ = p.udp.WriteToUDP(resp, client)
		}(query, addr)
	}
}

func (p *dnsProxy) serveTCP() {
	defer p.wg.Done()
	for {
		conn, err := p.tcp.Accept()
		if err != nil {
			return
		}
		go p.handleTCP(conn)
	}
}

func (p *dnsProxy) handleTCP(conn net.Conn) {
	defer conn.Close()
	for {
		_ = conn.SetReadDeadline(time.Now().Add(15 * time.Second))
		header := make([]byte, 2)
		if _, err := io.ReadFull(conn, header); err != nil {
			return
		}
		length := int(binary.BigEndian.Uint16(header))
		if length < 12 || length > 65535 {
			return
		}
		query := make([]byte, length)
		if _, err := io.ReadFull(conn, query); err != nil {
			return
		}
		resp, err := p.resolve(query)
		if err != nil || len(resp) < 12 {
			resp = dnsFailure(query)
		}
		_ = conn.SetWriteDeadline(time.Now().Add(10 * time.Second))
		out := make([]byte, 2+len(resp))
		binary.BigEndian.PutUint16(out[:2], uint16(len(resp)))
		copy(out[2:], resp)
		if _, err := conn.Write(out); err != nil {
			return
		}
	}
}

func (p *dnsProxy) resolve(query []byte) ([]byte, error) {
	if len(query) < 12 {
		return nil, errors.New("короткий DNS-запрос")
	}
	var lastErr error
	for _, upstream := range dnsUpstreams {
		resp, err := p.exchangeTCP(query, upstream)
		if err != nil {
			lastErr = err
			continue
		}
		if len(resp) >= 4 && (resp[3]&0x0f == 2 || resp[3]&0x0f == 5) {
			lastErr = errors.New("DNS-сервер вернул ошибку")
			continue
		}
		return resp, nil
	}
	if lastErr == nil {
		lastErr = errors.New("нет доступных DNS-серверов")
	}
	return nil, lastErr
}

func (p *dnsProxy) exchangeTCP(query []byte, upstream string) ([]byte, error) {
	host, portText, err := net.SplitHostPort(upstream)
	if err != nil {
		return nil, err
	}
	ip := net.ParseIP(host)
	if ip == nil {
		return nil, errors.New("некорректный DNS-сервер")
	}
	ip4 := ip.To4()
	if ip4 == nil {
		return nil, errors.New("DNS-сервер должен быть IPv4")
	}
	port, err := net.LookupPort("tcp", portText)
	if err != nil {
		return nil, err
	}
	conn, err := net.DialTimeout("tcp4", fmt.Sprintf("127.0.0.1:%d", p.socksPort), 4*time.Second)
	if err != nil {
		return nil, err
	}
	defer conn.Close()
	_ = conn.SetDeadline(time.Now().Add(8 * time.Second))

	if _, err := conn.Write([]byte{0x05, 0x01, 0x00}); err != nil {
		return nil, err
	}
	greeting := make([]byte, 2)
	if _, err := io.ReadFull(conn, greeting); err != nil {
		return nil, err
	}
	if greeting[0] != 0x05 || greeting[1] != 0x00 {
		return nil, errors.New("SOCKS5 не принял подключение")
	}
	req := make([]byte, 0, 10)
	req = append(req, 0x05, 0x01, 0x00, 0x01)
	req = append(req, ip4...)
	req = append(req, byte(port>>8), byte(port))
	if _, err := conn.Write(req); err != nil {
		return nil, err
	}
	reply := make([]byte, 4)
	if _, err := io.ReadFull(conn, reply); err != nil {
		return nil, err
	}
	if reply[0] != 0x05 || reply[1] != 0x00 {
		return nil, errors.New("SOCKS5 отклонил DNS-соединение")
	}
	var skip int
	switch reply[3] {
	case 0x01:
		skip = 4 + 2
	case 0x04:
		skip = 16 + 2
	case 0x03:
		lenByte := make([]byte, 1)
		if _, err := io.ReadFull(conn, lenByte); err != nil {
			return nil, err
		}
		skip = int(lenByte[0]) + 2
	default:
		return nil, errors.New("неизвестный тип адреса SOCKS5")
	}
	if _, err := io.ReadFull(conn, make([]byte, skip)); err != nil {
		return nil, err
	}
	frame := make([]byte, 2+len(query))
	binary.BigEndian.PutUint16(frame[:2], uint16(len(query)))
	copy(frame[2:], query)
	if _, err := conn.Write(frame); err != nil {
		return nil, err
	}
	lenBuf := make([]byte, 2)
	if _, err := io.ReadFull(conn, lenBuf); err != nil {
		return nil, err
	}
	respLen := int(binary.BigEndian.Uint16(lenBuf))
	if respLen < 12 || respLen > 65535 {
		return nil, errors.New("некорректный ответ DNS")
	}
	resp := make([]byte, respLen)
	if _, err := io.ReadFull(conn, resp); err != nil {
		return nil, err
	}
	return resp, nil
}

func dnsFailure(query []byte) []byte {
	resp := make([]byte, 12)
	if len(query) >= 2 {
		copy(resp[:2], query[:2])
	}
	resp[2] = 0x81
	resp[3] = 0x82
	return resp
}
