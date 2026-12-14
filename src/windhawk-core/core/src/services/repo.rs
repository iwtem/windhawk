//! Stable command names for offline callers. No endpoint, cache or HTTP client.

use std::sync::Arc;

use serde_json::Value;
use windhawk_core_ports::CancelToken;

use crate::error::CoreError;
use crate::runtime::PreparedOp;
use crate::session::SessionInner;

pub fn prepare_fetch_catalog(
    _session: &Arc<SessionInner>,
    _params: Value,
) -> Result<PreparedOp, CoreError> {
    Err(CoreError::invalid_request("The online catalog is unavailable offline"))
}

pub use prepare_fetch_catalog as prepare_fetch_mod_versions;
pub use prepare_fetch_catalog as prepare_fetch_repo_mod_source;

// A backup containing only a remote reference cannot be restored offline.
pub(crate) fn fetch_mod_source(
    _session: &Arc<SessionInner>,
    _mod_id: &str,
    _version: Option<&str>,
    _cancel: &CancelToken,
) -> Result<String, CoreError> {
    Err(CoreError::invalid_request("Import requires embedded source"))
}
