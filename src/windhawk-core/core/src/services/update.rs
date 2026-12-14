//! Keep IPC command names stable for existing clients, without an installer
//! download, temporary files or a process launch.

use std::sync::Arc;

use serde_json::Value;

use crate::error::CoreError;
use crate::runtime::PreparedOp;
use crate::session::SessionInner;

pub fn prepare_start_update(
    _session: &Arc<SessionInner>,
    _params: Value,
) -> Result<PreparedOp, CoreError> {
    Err(CoreError::invalid_request("Updates require an offline package"))
}

pub fn prepare_start_install_devtools(
    _session: &Arc<SessionInner>,
    _params: Value,
) -> Result<PreparedOp, CoreError> {
    Err(CoreError::invalid_request("Use preinstalled development tools"))
}
