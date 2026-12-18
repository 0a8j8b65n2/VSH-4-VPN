package main

import (
	"bufio"
	"bytes"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"os/exec"
	"strings"
	"sync"
	"sync/atomic"
	"time"
)

type syncBuffer struct {
	mu  sync.Mutex
	buf bytes.Buffer
}

func (b *syncBuffer) Write(p []byte) (int, error) {
	b.mu.Lock()
	defer b.mu.Unlock()
	if b.buf.Len() > 16*1024 {
		data := b.buf.Bytes()
		tail := append([]byte(nil), data[len(data)-8*1024:]...)
		b.buf.Reset()
		b.buf.Write(tail)
	}
	return b.buf.Write(p)
}

func (b *syncBuffer) String() string {
	b.mu.Lock()
	defer b.mu.Unlock()
	return b.buf.String()
}

func (b *syncBuffer) Reset() {
	b.mu.Lock()
	defer b.mu.Unlock()
	b.buf.Reset()
}

type netHelperClient struct {
	mu     sync.Mutex
	cmd    *exec.Cmd
	stdin  io.WriteCloser
	stdout *bufio.Reader
	stderr syncBuffer
	waitCh chan struct{}
	nextID int
	alive  atomic.Bool
}

func helperErrorText(detail string) string {
	text := strings.TrimSpace(detail)
	lower := strings.ToLower(text)
	if strings.Contains(lower, "request dismissed") || strings.Contains(lower, "dismissed") {
		return "подтверждение прав администратора отменено"
	}
	if strings.Contains(lower, "not authorized") || strings.Contains(lower, "not authorised") {
		return "нет прав администратора (pkexec)"
	}
	if text == "" {
		return "сетевой помощник завершился"
	}
	return text
}

func newNetHelperClient() *netHelperClient {
	return &netHelperClient{nextID: 1}
}

func (c *netHelperClient) startLocked() error {
	if c.alive.Load() && c.cmd != nil {
		return nil
	}
	exe, err := os.Executable()
	if err != nil {
		return fmt.Errorf("не удалось определить путь к vshvpn-core: %w", err)
	}
	var cmd *exec.Cmd
	if os.Geteuid() == 0 {
		cmd = exec.Command(exe, "--net-helper")
	} else {
		pkexec, err := exec.LookPath("pkexec")
		if err != nil {
			return errors.New("для системного VPN не найден pkexec (polkit)")
		}
		cmd = exec.Command(pkexec, exe, "--net-helper")
	}
	stdin, err := cmd.StdinPipe()
	if err != nil {
		return err
	}
	stdout, err := cmd.StdoutPipe()
	if err != nil {
		_ = stdin.Close()
		return err
	}
	c.stderr.Reset()
	cmd.Stderr = &c.stderr
	if err := cmd.Start(); err != nil {
		_ = stdin.Close()
		return fmt.Errorf("не удалось запустить сетевой помощник: %w", err)
	}
	c.cmd = cmd
	c.stdin = stdin
	c.stdout = bufio.NewReaderSize(stdout, 64*1024)
	waitCh := make(chan struct{})
	c.waitCh = waitCh
	c.alive.Store(true)
	proc := cmd
	go func() {
		_ = proc.Wait()
		close(waitCh)
	}()
	return nil
}

func (c *netHelperClient) stopLocked(kill bool) string {
	detail := strings.TrimSpace(c.stderr.String())
	if c.stdin != nil {
		_ = c.stdin.Close()
		c.stdin = nil
	}
	if c.cmd != nil && c.cmd.Process != nil && kill {
		_ = c.cmd.Process.Kill()
	}
	if c.waitCh != nil {
		select {
		case <-c.waitCh:
		case <-time.After(700 * time.Millisecond):
			if c.cmd != nil && c.cmd.Process != nil {
				_ = c.cmd.Process.Kill()
			}
			select {
			case <-c.waitCh:
			case <-time.After(300 * time.Millisecond):
			}
		}
	}
	c.alive.Store(false)
	c.cmd = nil
	c.stdout = nil
	c.waitCh = nil
	if detail == "" {
		detail = strings.TrimSpace(c.stderr.String())
	}
	return detail
}

func (c *netHelperClient) request(method string, params any, timeout time.Duration) (map[string]any, error) {
	c.mu.Lock()
	defer c.mu.Unlock()
	if err := c.startLocked(); err != nil {
		return nil, err
	}
	id := c.nextID
	c.nextID++
	req := map[string]any{
		"id":     id,
		"method": method,
	}
	if params != nil {
		req["params"] = params
	}
	data, err := json.Marshal(req)
	if err != nil {
		return nil, err
	}
	data = append(data, '\n')
	if _, err := c.stdin.Write(data); err != nil {
		detail := c.stopLocked(true)
		if detail == "" {
			detail = err.Error()
		}
		return nil, errors.New(helperErrorText(detail))
	}
	type readResult struct {
		data []byte
		err  error
	}
	lineCh := make(chan readResult, 1)
	reader := c.stdout
	go func() {
		line, err := reader.ReadBytes('\n')
		lineCh <- readResult{data: line, err: err}
	}()
	select {
	case res := <-lineCh:
		if res.err != nil {
			detail := c.stopLocked(true)
			if detail == "" {
				if errors.Is(res.err, io.EOF) {
					detail = "сетевой помощник завершился"
				} else {
					detail = res.err.Error()
				}
			}
			return nil, errors.New(helperErrorText(detail))
		}
		var resp struct {
			ID     int            `json:"id"`
			Result map[string]any `json:"result"`
			Error  string         `json:"error"`
		}
		if err := json.Unmarshal(bytes.TrimSpace(res.data), &resp); err != nil {
			return nil, errors.New("некорректный ответ сетевого помощника")
		}
		if resp.Error != "" {
			return nil, errors.New(resp.Error)
		}
		if resp.Result == nil {
			resp.Result = map[string]any{}
		}
		return resp.Result, nil
	case <-time.After(timeout):
		detail := c.stopLocked(true)
		if detail != "" {
			return nil, fmt.Errorf("истекло время ожидания сетевого помощника: %s", helperErrorText(detail))
		}
		return nil, errors.New("истекло время ожидания сетевого помощника")
	}
}

func (c *netHelperClient) up(socksPort int, serverIPs []string, tunName string) error {
	params := map[string]any{
		"socks_port": socksPort,
		"server_ips": serverIPs,
		"tun_name":   tunName,
	}
	_, err := c.request("up", params, 120*time.Second)
	return err
}

func (c *netHelperClient) down() error {
	_, err := c.request("down", map[string]any{}, 8*time.Second)
	if err != nil {
		return nil
	}
	return nil
}

func (c *netHelperClient) close() {
	c.mu.Lock()
	defer c.mu.Unlock()
	if c.cmd == nil && !c.alive.Load() {
		return
	}
	if c.stdin != nil {
		req := map[string]any{
			"id":     c.nextID,
			"method": "quit",
		}
		c.nextID++
		data, _ := json.Marshal(req)
		data = append(data, '\n')
		if _, err := c.stdin.Write(data); err == nil && c.stdout != nil {
			done := make(chan struct{})
			go func() {
				_, _ = c.stdout.ReadBytes('\n')
				close(done)
			}()
			select {
			case <-done:
			case <-time.After(2500 * time.Millisecond):
			}
		}
	}
	c.stopLocked(false)
}
