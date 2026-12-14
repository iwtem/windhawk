//! Offline desktop transport shared by the CLI, bridge, and management UI.
//! Reject before URL parsing, DNS, proxy lookup, file creation or sink callbacks.

use windhawk_core_ports::{CancelToken, Http, HttpError, HttpRequest, HttpResponse, HttpSink};

pub struct WindowsHttp;

impl Http for WindowsHttp {
    fn get(
        &self,
        _request: &HttpRequest,
        cancel: &CancelToken,
        _sink: &mut dyn HttpSink,
    ) -> Result<HttpResponse, HttpError> {
        if cancel.is_canceled() {
            return Err(HttpError::Canceled);
        }
        Err(HttpError::transport("Offline calendar build", 50)) // ERROR_NOT_SUPPORTED
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    struct NoResponse;

    impl HttpSink for NoResponse {
        fn on_response(&mut self, _: u16, _: Option<u64>) {
            panic!("unexpected HTTP response");
        }
        fn on_chunk(&mut self, _: &[u8]) {
            panic!("unexpected HTTP data");
        }
    }

    #[test]
    fn rejects_requests_before_any_io() {
        let request = HttpRequest {
            url: "https://offline.invalid/".into(),
            user_agent: None,
            accept_compression: false,
            if_none_match: None,
            ignore_cert_errors: false,
            max_bytes: 1024,
        };
        let token = CancelToken::new();
        assert!(matches!(
            WindowsHttp.get(&request, &token, &mut NoResponse),
            Err(HttpError::Transport { os_error: 50, .. })
        ));
        token.cancel();
        assert!(matches!(
            WindowsHttp.get(&request, &token, &mut NoResponse),
            Err(HttpError::Canceled)
        ));
    }
}
