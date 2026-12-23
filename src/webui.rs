use std::ffi::{c_char, c_int, c_void, CStr, CString};
use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::sync::Arc;
use std::thread;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

const INDEX_HTML: &str = include_str!("ui/index.html");
const STYLES_CSS: &str = include_str!("ui/styles.css");
const ICONS_JS: &str = include_str!("ui/icons.js");
const VIEWS_JS: &str = include_str!("ui/views.js");
const APP_JS: &str = include_str!("ui/app.js");

extern "C" {
    fn dd_web_bridge_create() -> *mut c_void;
    fn dd_web_bridge_destroy(b: *mut c_void);
    fn dd_web_bridge_start_scan(b: *mut c_void, path: *const c_char);
    fn dd_web_bridge_get_state_json(b: *mut c_void) -> *mut c_char;
    fn dd_web_bridge_action_json(
        b: *mut c_void,
        action: *const c_char,
        arg1: *const c_char,
        arg2: c_int,
    ) -> *mut c_char;
    fn dd_web_bridge_get_app_icon_path(
        b: *mut c_void,
        app_index: c_int,
        out_buf: *mut c_char,
        cap: c_int,
    ) -> bool;
    fn dd_web_bridge_free_str(s: *mut c_char);
    fn dd_webview_available() -> bool;
    fn dd_run_webview_window(
        url: *const c_char,
        title: *const c_char,
        width: c_int,
        height: c_int,
    ) -> c_int;
}

struct BridgeHandle(*mut c_void);
unsafe impl Send for BridgeHandle {}
unsafe impl Sync for BridgeHandle {}

impl Drop for BridgeHandle {
    fn drop(&mut self) {
        if !self.0.is_null() {
            unsafe { dd_web_bridge_destroy(self.0) };
        }
    }
}

fn generate_token() -> String {
    let mut bytes = [0u8; 16];
    if let Ok(mut f) = std::fs::File::open("/dev/urandom") {
        let _ = f.read_exact(&mut bytes);
    } else {
        let nanos = SystemTime::now()
            .duration_since(UNIX_EPOCH)
            .map(|d| d.as_nanos())
            .unwrap_or(42);
        for (i, b) in bytes.iter_mut().enumerate() {
            *b = ((nanos >> ((i % 8) * 8)) ^ (std::process::id() as u128)) as u8;
        }
    }
    bytes.iter().map(|b| format!("{:02x}", b)).collect()
}

fn parse_json_str(chars: &mut std::iter::Peekable<std::str::Chars<'_>>) -> String {
    let mut out = String::new();
    while let Some(c) = chars.next() {
        if c == '\\' {
            if let Some(esc) = chars.next() {
                match esc {
                    '"' => out.push('"'),
                    '\\' => out.push('\\'),
                    '/' => out.push('/'),
                    'n' => out.push('\n'),
                    'r' => out.push('\r'),
                    't' => out.push('\t'),
                    'b' => out.push('\x08'),
                    'f' => out.push('\x0c'),
                    'u' => {
                        let mut hex = String::with_capacity(4);
                        for _ in 0..4 {
                            if let Some(h) = chars.next() {
                                hex.push(h);
                            }
                        }
                        if let Ok(code) = u32::from_str_radix(&hex, 16) {
                            if let Some(ch) = char::from_u32(code) {
                                out.push(ch);
                            }
                        }
                    }
                    other => out.push(other),
                }
            }
        } else if c == '"' {
            break;
        } else {
            out.push(c);
        }
    }
    out
}

fn parse_action_json(body: &str) -> (String, String, i32) {
    let mut action = String::new();
    let mut arg1 = String::new();
    let mut arg2: i32 = 0;

    let mut chars = body.chars().peekable();
    while let Some(&c) = chars.peek() {
        if c == '{' {
            chars.next();
            break;
        }
        chars.next();
    }

    loop {
        while matches!(chars.peek(), Some(c) if c.is_whitespace() || *c == ',') {
            chars.next();
        }
        match chars.peek() {
            Some('"') => {
                chars.next();
            }
            _ => break,
        }
        let key = parse_json_str(&mut chars);
        while matches!(chars.peek(), Some(c) if c.is_whitespace() || *c == ':') {
            chars.next();
        }
        match chars.peek() {
            Some('"') => {
                chars.next();
                let val = parse_json_str(&mut chars);
                if key == "action" {
                    action = val;
                } else if key == "arg1" {
                    arg1 = val;
                }
            }
            Some(c) if c.is_ascii_digit() || *c == '-' => {
                let mut num = String::new();
                while let Some(&nc) = chars.peek() {
                    if nc.is_ascii_digit() || nc == '-' {
                        num.push(nc);
                        chars.next();
                    } else {
                        break;
                    }
                }
                if key == "arg2" {
                    arg2 = num.parse::<i32>().unwrap_or(0);
                }
            }
            Some(_) => {
                while let Some(&nc) = chars.peek() {
                    if nc == ',' || nc == '}' {
                        break;
                    }
                    chars.next();
                }
            }
            None => break,
        }
    }
    (action, arg1, arg2)
}

fn send_response(stream: &mut TcpStream, status: &str, content_type: &str, body: &[u8]) {
    let header = format!(
        "HTTP/1.1 {}\r\nContent-Type: {}\r\nContent-Length: {}\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
        status,
        content_type,
        body.len()
    );
    let _ = stream.write_all(header.as_bytes());
    let _ = stream.write_all(body);
}

fn read_http_request(stream: &mut TcpStream) -> Option<(String, String, String, String)> {
    let mut data: Vec<u8> = Vec::with_capacity(4096);
    let mut tmp = [0u8; 4096];
    let header_end;
    loop {
        let n = stream.read(&mut tmp).ok()?;
        if n == 0 {
            return None;
        }
        data.extend_from_slice(&tmp[..n]);
        if let Some(pos) = data.windows(4).position(|w| w == b"\r\n\r\n") {
            header_end = pos + 4;
            break;
        }
        if data.len() > 65536 {
            return None;
        }
    }

    let hdr_str = String::from_utf8_lossy(&data[..header_end - 4]).into_owned();
    let mut lines = hdr_str.lines();
    let first = lines.next().unwrap_or("");
    let mut parts = first.split_whitespace();
    let method = parts.next().unwrap_or("").to_string();
    let path = parts.next().unwrap_or("/").to_string();

    let mut hdr_token = String::new();
    let mut content_len: usize = 0;
    for line in lines {
        if let Some((k, v)) = line.split_once(':') {
            if k.eq_ignore_ascii_case("X-DiskDive-Token") {
                hdr_token = v.trim().to_string();
            } else if k.eq_ignore_ascii_case("Content-Length") {
                content_len = v.trim().parse::<usize>().unwrap_or(0).min(1024 * 1024);
            }
        }
    }

    while data.len() < header_end + content_len {
        let n = stream.read(&mut tmp).ok()?;
        if n == 0 {
            break;
        }
        data.extend_from_slice(&tmp[..n]);
    }

    let body_end = (header_end + content_len).min(data.len());
    let body_str = String::from_utf8_lossy(&data[header_end..body_end]).into_owned();
    Some((method, path, hdr_token, body_str))
}

fn handle_client(mut stream: TcpStream, bridge: Arc<BridgeHandle>, token: Arc<String>) {
    let _ = stream.set_read_timeout(Some(Duration::from_secs(5)));
    let _ = stream.set_write_timeout(Some(Duration::from_secs(5)));
    let Some((method, path, hdr_token, body_str)) = read_http_request(&mut stream) else {
        return;
    };

    if method == "GET" && (path == "/" || path.starts_with("/?")) {
        send_response(
            &mut stream,
            "200 OK",
            "text/html; charset=utf-8",
            INDEX_HTML.as_bytes(),
        );
        return;
    }
    if method == "GET" && path == "/styles.css" {
        send_response(
            &mut stream,
            "200 OK",
            "text/css; charset=utf-8",
            STYLES_CSS.as_bytes(),
        );
        return;
    }
    if method == "GET" && path == "/icons.js" {
        send_response(
            &mut stream,
            "200 OK",
            "application/javascript; charset=utf-8",
            ICONS_JS.as_bytes(),
        );
        return;
    }
    if method == "GET" && path == "/views.js" {
        send_response(
            &mut stream,
            "200 OK",
            "application/javascript; charset=utf-8",
            VIEWS_JS.as_bytes(),
        );
        return;
    }
    if method == "GET" && path == "/app.js" {
        send_response(
            &mut stream,
            "200 OK",
            "application/javascript; charset=utf-8",
            APP_JS.as_bytes(),
        );
        return;
    }

    if method == "GET" && path.starts_with("/api/icon?") {
        let query = &path["/api/icon?".len()..];
        let mut q_token = "";
        let mut q_idx: Option<i32> = None;
        for pair in query.split('&') {
            if let Some((k, v)) = pair.split_once('=') {
                if k == "token" {
                    q_token = v;
                } else if k == "index" {
                    q_idx = v.parse::<i32>().ok();
                }
            }
        }
        if q_token != *token && hdr_token != *token {
            send_response(&mut stream, "403 Forbidden", "text/plain", b"forbidden");
            return;
        }
        let Some(app_idx) = q_idx else {
            send_response(&mut stream, "400 Bad Request", "text/plain", b"bad index");
            return;
        };
        let mut path_buf = vec![0u8; 512];
        let ok = unsafe {
            dd_web_bridge_get_app_icon_path(
                bridge.0,
                app_idx,
                path_buf.as_mut_ptr() as *mut c_char,
                path_buf.len() as c_int,
            )
        };
        if !ok {
            send_response(&mut stream, "404 Not Found", "text/plain", b"no icon");
            return;
        }
        let icon_path = unsafe {
            CStr::from_ptr(path_buf.as_ptr() as *const c_char)
                .to_string_lossy()
                .into_owned()
        };
        let Ok(bytes) = std::fs::read(&icon_path) else {
            send_response(&mut stream, "404 Not Found", "text/plain", b"missing");
            return;
        };
        let ctype = if icon_path.ends_with(".svg") || icon_path.ends_with(".svgz") {
            "image/svg+xml"
        } else if icon_path.ends_with(".jpg") || icon_path.ends_with(".jpeg") {
            "image/jpeg"
        } else if icon_path.ends_with(".xpm") {
            "image/x-xpixmap"
        } else {
            "image/png"
        };
        send_response(&mut stream, "200 OK", ctype, &bytes);
        return;
    }

    if path.starts_with("/api/") && hdr_token != *token {
        send_response(
            &mut stream,
            "403 Forbidden",
            "application/json",
            b"{\"error\":\"forbidden\"}",
        );
        return;
    }

    if method == "GET" && path == "/api/state" {
        let ptr = unsafe { dd_web_bridge_get_state_json(bridge.0) };
        if ptr.is_null() {
            send_response(
                &mut stream,
                "500 Internal Server Error",
                "application/json",
                b"{}",
            );
            return;
        }
        let body = unsafe { CStr::from_ptr(ptr).to_bytes().to_vec() };
        unsafe { dd_web_bridge_free_str(ptr) };
        send_response(
            &mut stream,
            "200 OK",
            "application/json; charset=utf-8",
            &body,
        );
        return;
    }

    if method == "POST" && path == "/api/action" {
        let (action, arg1, arg2) = parse_action_json(&body_str);
        if action.is_empty() {
            send_response(
                &mut stream,
                "400 Bad Request",
                "application/json",
                b"{\"ok\":false,\"error\":\"missing action\"}",
            );
            return;
        }
        let c_act = CString::new(action).unwrap_or_else(|_| CString::new("").unwrap());
        let c_arg1 = CString::new(arg1).unwrap_or_else(|_| CString::new("").unwrap());
        let ptr =
            unsafe { dd_web_bridge_action_json(bridge.0, c_act.as_ptr(), c_arg1.as_ptr(), arg2) };
        if ptr.is_null() {
            send_response(
                &mut stream,
                "500 Internal Server Error",
                "application/json",
                b"{}",
            );
            return;
        }
        let body = unsafe { CStr::from_ptr(ptr).to_bytes().to_vec() };
        unsafe { dd_web_bridge_free_str(ptr) };
        send_response(
            &mut stream,
            "200 OK",
            "application/json; charset=utf-8",
            &body,
        );
        return;
    }

    send_response(&mut stream, "404 Not Found", "text/plain", b"Not Found");
}

/// Starts the embedded loopback WebView UI. Returns Ok(0) when closed, or Err(()) to fall back to Cairo.
pub fn run_webview_gui(initial_scan: Option<&str>) -> Result<i32, ()> {
    if !unsafe { dd_webview_available() } {
        return Err(());
    }
    let listener = TcpListener::bind("127.0.0.1:0").map_err(|_| ())?;
    let port = listener.local_addr().map_err(|_| ())?.port();
    let token = Arc::new(generate_token());

    let raw = unsafe { dd_web_bridge_create() };
    if raw.is_null() {
        return Err(());
    }
    let bridge = Arc::new(BridgeHandle(raw));

    if let Some(p) = initial_scan {
        if let Ok(cp) = CString::new(p) {
            unsafe { dd_web_bridge_start_scan(bridge.0, cp.as_ptr()) };
        }
    }

    let srv_bridge = Arc::clone(&bridge);
    let srv_token = Arc::clone(&token);
    thread::spawn(move || {
        for incoming in listener.incoming() {
            if let Ok(stream) = incoming {
                let b = Arc::clone(&srv_bridge);
                let t = Arc::clone(&srv_token);
                thread::spawn(move || handle_client(stream, b, t));
            }
        }
    });

    let url = format!("http://127.0.0.1:{}/?token={}", port, token);
    let c_url = CString::new(url).map_err(|_| ())?;
    let c_title = CString::new("DiskDive").map_err(|_| ())?;
    let rc = unsafe { dd_run_webview_window(c_url.as_ptr(), c_title.as_ptr(), 1340, 860) };
    if rc == 0 {
        Ok(0)
    } else {
        Err(())
    }
}

#[cfg(test)]
mod tests {
    use super::parse_action_json;

    #[test]
    fn test_parse_action_json_ignores_keys_in_strings() {
        let body =
            r#"{"action":"reveal_path","arg1":"/tmp/weird \"arg2\":999/file\u0020name","arg2":42}"#;
        let (act, arg1, arg2) = parse_action_json(body);
        assert_eq!(act, "reveal_path");
        assert_eq!(arg1, "/tmp/weird \"arg2\":999/file name");
        assert_eq!(arg2, 42);
    }

    #[test]
    fn test_parse_action_json_negative_and_missing_fields() {
        let (act, arg1, arg2) = parse_action_json(r#"{"action":"navigate","arg2":-5}"#);
        assert_eq!(act, "navigate");
        assert_eq!(arg1, "");
        assert_eq!(arg2, -5);
    }
}
