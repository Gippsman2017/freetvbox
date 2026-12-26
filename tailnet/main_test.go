package main

import (
	"encoding/json"
	"io"
	"net"
	"net/http"
	"net/http/httptest"
	"net/netip"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"tailscale.com/ipn/ipnstate"
	"tailscale.com/tailcfg"
)

func TestNeedsLoginCarriesTheSignInLink(t *testing.T) {
	got := statusFrom(&ipnstate.Status{BackendState: "NeedsLogin",
		AuthURL: "https://login.tailscale.com/a/abc"})
	want := status{State: "needs-login", Login: "https://login.tailscale.com/a/abc"}
	if got != want {
		t.Fatalf("got %+v, want %+v", got, want)
	}
}

func TestRunningCarriesNameAddressAndAccount(t *testing.T) {
	got := statusFrom(&ipnstate.Status{
		BackendState: "Running",
		Self: &ipnstate.PeerStatus{DNSName: "freetvbox.tail1234.ts.net.", UserID: 7,
			TailscaleIPs: []netip.Addr{netip.MustParseAddr("100.101.102.103")}},
		User: map[tailcfg.UserID]tailcfg.UserProfile{7: {LoginName: "you@example.com"}},
	})
	want := status{State: "running", Name: "freetvbox", Address: "100.101.102.103",
		Account: "you@example.com"}
	if got != want {
		t.Fatalf("got %+v, want %+v", got, want)
	}
}

func TestRunningCarriesThePublicAddressOfTheHome(t *testing.T) {
	endpoints := map[string][]string{
		"203.1.2.3": {"192.168.1.51:41641", "100.64.1.2:41641", "[2001:db8::1]:41641", "bad",
			"203.1.2.3:29811"},
		"": {"10.0.0.2:41641", "172.17.0.1:41641", "169.254.1.1:1"},
	}
	for want, addresses := range endpoints {
		got := statusFrom(&ipnstate.Status{BackendState: "Running",
			Self: &ipnstate.PeerStatus{Addrs: addresses}})
		if got.Home != want {
			t.Fatalf("got %q, want %q", got.Home, want)
		}
	}
}

func TestOtherBackendStatesCountAsStarting(t *testing.T) {
	for _, backend := range []string{"NoState", "Starting", "Stopped", ""} {
		if got := statusFrom(&ipnstate.Status{BackendState: backend}); got.State != "starting" {
			t.Fatalf("%q gave %+v", backend, got)
		}
	}
}

func TestStatusFileIsReplacedWhole(t *testing.T) {
	file := filepath.Join(t.TempDir(), "status.json")
	writeStatus(file, status{State: "starting"})
	writeStatus(file, status{State: "running", Name: "freetvbox"})
	text, err := os.ReadFile(file)
	if err != nil {
		t.Fatal(err)
	}
	var got status
	if err := json.Unmarshal(text, &got); err != nil || got.Name != "freetvbox" {
		t.Fatalf("got %s (%v)", text, err)
	}
}

func TestProxyKeepsHostAndRanges(t *testing.T) {
	body := strings.Repeat("0123456789", 1000)
	backend := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Header().Set("X-Seen-Host", r.Host)
		http.ServeContent(w, r, "recording.ts", time.Time{}, strings.NewReader(body))
	}))
	defer backend.Close()
	front := httptest.NewServer(webAppProxy(mustParse(t, backend.URL)))
	defer front.Close()
	request, _ := http.NewRequest("GET", front.URL+"/media/recording.ts", nil)
	request.Host = "freetvbox"
	request.Header.Set("Range", "bytes=10-19")
	response, err := http.DefaultClient.Do(request)
	if err != nil {
		t.Fatal(err)
	}
	defer response.Body.Close()
	got, _ := io.ReadAll(response.Body)
	if response.StatusCode != 206 || string(got) != "0123456789" {
		t.Fatalf("got %d %q", response.StatusCode, got)
	}
	if host := response.Header.Get("X-Seen-Host"); host != "freetvbox" {
		t.Fatalf("web app saw host %q", host)
	}
}

func TestProxyPassesALiveStreamOnAtOnce(t *testing.T) {
	release := make(chan struct{})
	backend := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Write([]byte("first"))
		w.(http.Flusher).Flush()
		<-release
	}))
	defer backend.Close()
	defer close(release)
	front := httptest.NewServer(webAppProxy(mustParse(t, backend.URL)))
	defer front.Close()
	response, err := http.Get(front.URL + "/media/channel")
	if err != nil {
		t.Fatal(err)
	}
	defer response.Body.Close()
	first := make([]byte, 5)
	done := make(chan error, 1)
	go func() { _, err := io.ReadFull(response.Body, first); done <- err }()
	select {
	case err := <-done:
		if err != nil || string(first) != "first" {
			t.Fatalf("got %q (%v)", first, err)
		}
	case <-time.After(3 * time.Second):
		t.Fatal("the first chunk did not arrive while the stream stayed open")
	}
}

func mustParse(t *testing.T, raw string) *url.URL {
	parsed, err := url.Parse(raw)
	if err != nil {
		t.Fatal(err)
	}
	return parsed
}

func TestServerClosesEachConnectionLikeTheWebApp(t *testing.T) {
	backend := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		w.Write([]byte("ok"))
	}))
	defer backend.Close()
	listener, err := net.Listen("tcp", "127.0.0.1:0")
	if err != nil {
		t.Fatal(err)
	}
	server := webAppServer(webAppProxy(mustParse(t, backend.URL)))
	go server.Serve(listener)
	defer server.Close()
	connection, err := net.Dial("tcp", listener.Addr().String())
	if err != nil {
		t.Fatal(err)
	}
	defer connection.Close()
	connection.SetDeadline(time.Now().Add(3 * time.Second))
	request := "GET /dom.js HTTP/1.1\r\nHost: freetvbox-1a2b\r\n\r\n"
	if _, err := connection.Write([]byte(request)); err != nil {
		t.Fatal(err)
	}
	reply, err := io.ReadAll(connection)
	if err != nil {
		t.Fatalf("the connection stayed open after the reply: %v", err)
	}
	if !strings.Contains(string(reply), "Connection: close") || !strings.HasSuffix(string(reply), "ok") {
		t.Fatalf("got %q", reply)
	}
}

func TestAwayFromHomeForwardsOnlyTheWebApp(t *testing.T) {
	target := mustParse(t, webApp)
	if target.Hostname() != "127.0.0.1" || target.Port() != "80" {
		t.Fatalf("the tailnet forwards to %s, not the web app", webApp)
	}
	if tailnetPort != ":80" {
		t.Fatalf("the tailnet listens on %s, not the web app port", tailnetPort)
	}
}
