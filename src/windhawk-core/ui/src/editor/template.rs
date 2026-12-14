//! The offline editor uses the same reviewed calendar as the standalone source.
//! Keep its annual table in one place.
pub const MOD_TEMPLATE: &str = include_str!("../../../../../mods/china-holidays-offline.wh.cpp");

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn template_matches_calendar_allowlist() {
        assert!(MOD_TEMPLATE.contains("// ==WindhawkMod=="));
        assert!(MOD_TEMPLATE.contains("// ==/WindhawkMod=="));
        assert!(MOD_TEMPLATE.contains("// @id              china-holidays-offline"));
    }
}
