package main

import (
	"fmt"
	"os"
	"os/exec"
	"strconv"
	"strings"
	"sync"
	"syscall"
	"time"

	"github.com/xjasonlyu/tun2socks/v2/engine"
)

var androidTunMu sync.Mutex
var androidTunCmd *exec.Cmd

func runTunProxy(fd, socksPort int) {
	engine.Insert(&engine.Key{
		MTU:                      1500,
		Proxy:                    fmt.Sprintf("socks5://127.0.0.1:%d", socksPort),
		Device:                   fmt.Sprintf("fd://%d", fd),
		LogLevel:                 "error",
		UDPTimeout:               5 * time.Minute,
		TCPModerateReceiveBuffer: true,
	})
	engine.Start()
	select {}
}

func startTunFD(socksPort, fd int) error {
	androidTunMu.Lock()
	defer androidTunMu.Unlock()
	stopTunFDLocked()
	exe, err := os.Executable()
	if err != nil {
		return err
	}
	logPath := fmt.Sprintf("%s/vshvpn-tun-%d.log", os.TempDir(), time.Now().UnixNano())
	logFile, _ := os.OpenFile(logPath, os.O_CREATE|os.O_WRONLY|os.O_TRUNC, 0600)
	dupFD, err := syscall.Dup(fd)
	if err != nil {
		if logFile != nil {
			_ = logFile.Close()
			_ = os.Remove(logPath)
		}
		return fmt.Errorf("dup tun fd: %v", err)
	}
	tunFile := os.NewFile(uintptr(dupFD), "tun")
	cmd := exec.Command(exe, "--tun-proxy", "--fd", "3", "--socks", strconv.Itoa(socksPort))
	cmd.ExtraFiles = []*os.File{tunFile}
	if logFile != nil {
		cmd.Stdout = logFile
		cmd.Stderr = logFile
	}
	if err := cmd.Start(); err != nil {
		if logFile != nil {
			_ = logFile.Close()
			_ = os.Remove(logPath)
		}
		_ = tunFile.Close()
		return err
	}
	_ = tunFile.Close()
	androidTunCmd = cmd
	done := make(chan error, 1)
	go func() { done <- cmd.Wait() }()
	select {
	case waitErr := <-done:
		if logFile != nil {
			_ = logFile.Close()
		}
		b, _ := os.ReadFile(logPath)
		msg := strings.TrimSpace(string(b))
		_ = os.Remove(logPath)
		if len(msg) > 500 {
			msg = msg[len(msg)-500:]
		}
		msg = compactError(msg)
		if msg != "" {
			return fmt.Errorf("tun proxy exited: %s", msg)
		}
		if waitErr != nil {
			return fmt.Errorf("tun proxy exited: %v", waitErr)
		}
		return fmt.Errorf("tun proxy exited")
	case <-time.After(700 * time.Millisecond):
		if logFile != nil {
			_ = logFile.Close()
		}
	}
	return nil
}

func compactError(msg string) string {
	if msg == "" {
		return msg
	}
	if i := strings.Index(msg, "\"msg\":\""); i >= 0 {
		rest := msg[i+7:]
		if j := strings.Index(rest, "\""); j >= 0 {
			return rest[:j]
		}
	}
	lines := strings.Split(msg, "\n")
	for _, line := range lines {
		line = strings.TrimSpace(line)
		if line == "" || strings.HasPrefix(line, "goroutine ") || strings.HasPrefix(line, "github.com/") || strings.HasPrefix(line, "main.") || strings.HasPrefix(line, "runtime.") {
			continue
		}
		return line
	}
	return msg
}

func stopTunFD() {
	androidTunMu.Lock()
	defer androidTunMu.Unlock()
	stopTunFDLocked()
}

func stopTunFDLocked() {
	if androidTunCmd != nil && androidTunCmd.Process != nil {
		_ = androidTunCmd.Process.Kill()
		_, _ = androidTunCmd.Process.Wait()
	}
	androidTunCmd = nil
}
