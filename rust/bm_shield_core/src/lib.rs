use std::collections::HashSet;
use std::ffi::CStr;
use std::os::raw::c_char;

/// Native Rust filter engine exposed over a C ABI for BM::SafeBrowser().
/// Can be backed by `adblock-rust` later without changing the C++ FFI boundary.
pub struct BmShieldEngine {
    blocked_domains: HashSet<String>,
    allow_domains: HashSet<String>,
}

impl BmShieldEngine {
    fn new() -> Self {
        Self {
            blocked_domains: HashSet::new(),
            allow_domains: HashSet::new(),
        }
    }

    fn add_rule(&mut self, raw: &str) {
        let mut line = raw.trim().to_ascii_lowercase();
        if line.is_empty() || line.starts_with('#') || line.starts_with('!') || line.starts_with('[') {
            return;
        }
        if line.contains("##") || line.contains("#@#") {
            return;
        }

        let is_allow = if let Some(rest) = line.strip_prefix("@@") {
            line = rest.to_string();
            true
        } else {
            false
        };

        if let Some(idx) = line.find('$') {
            line.truncate(idx);
        }

        let domain = if let Some(rest) = line.strip_prefix("||") {
            let trimmed = rest.split(['^', '/']).next().unwrap_or("");
            trimmed.to_string()
        } else if line.starts_with("0.0.0.0 ") || line.starts_with("127.0.0.1 ") {
            line.split_whitespace().nth(1).unwrap_or("").to_string()
        } else if !line.contains(' ') && !line.contains('/') && !line.contains('*') {
            line
        } else {
            String::new()
        };

        if domain.contains('.') && !domain.contains('*') {
            if is_allow {
                self.allow_domains.insert(domain);
            } else {
                self.blocked_domains.insert(domain);
            }
        }
    }

    fn matches_host(set: &HashSet<String>, host: &str) -> bool {
        if set.contains(host) {
            return true;
        }
        let mut rest = host;
        while let Some(dot) = rest.find('.') {
            rest = &rest[dot + 1..];
            if set.contains(rest) {
                return true;
            }
        }
        false
    }

    fn should_block(&self, host: &str) -> bool {
        let h = host.trim().to_ascii_lowercase();
        if h.is_empty() {
            return false;
        }
        if Self::matches_host(&self.allow_domains, &h) {
            return false;
        }
        Self::matches_host(&self.blocked_domains, &h)
    }
}

#[no_mangle]
pub extern "C" fn bm_shield_create() -> *mut BmShieldEngine {
    Box::into_raw(Box::new(BmShieldEngine::new()))
}

#[no_mangle]
pub unsafe extern "C" fn bm_shield_destroy(engine: *mut BmShieldEngine) {
    if !engine.is_null() {
        drop(Box::from_raw(engine));
    }
}

#[no_mangle]
pub unsafe extern "C" fn bm_shield_add_rule(engine: *mut BmShieldEngine, rule_utf8: *const c_char) {
    if engine.is_null() || rule_utf8.is_null() {
        return;
    }
    if let Ok(s) = CStr::from_ptr(rule_utf8).to_str() {
        (*engine).add_rule(s);
    }
}

#[no_mangle]
pub unsafe extern "C" fn bm_shield_should_block(engine: *const BmShieldEngine, host_utf8: *const c_char) -> bool {
    if engine.is_null() || host_utf8.is_null() {
        return false;
    }
    match CStr::from_ptr(host_utf8).to_str() {
        Ok(host) => (*engine).should_block(host),
        Err(_) => false,
    }
}
