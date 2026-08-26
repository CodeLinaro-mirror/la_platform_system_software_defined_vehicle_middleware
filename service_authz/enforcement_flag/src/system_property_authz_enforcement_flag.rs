// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//      http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

//! Authz enforcement flag implementation which uses Android system property.

use anyhow::anyhow;
use log::error;
use rustutils::android::system_properties::read;
use std::marker::{Send, Sync};
use tracing::{instrument, trace_span};

use sdv_authz::{AuthzEnforcementFlag, AuthzStrategy};

const AUTHZ_ENFORCEMENT_FLAG: &str = "sdv.authz.enable";

// The SDV Comms Stack is running on the vendor partition on Android 15,
// thus the property is different there.
const AUTHZ_ENFORCEMENT_FLAG_A15: &str = "vendor.sdv.authz.enable";

/// System property based implementation of AuthzEnforcementFlag trait.
pub struct SystemPropertyAuthzEnforcementFlag {
    property_path: &'static str,
}

impl SystemPropertyAuthzEnforcementFlag {
    /// Creates new instance of SystemPropertyAuthzEnforcementFlag.
    #[allow(clippy::new_without_default)]
    pub fn new() -> Self {
        Self { property_path: AUTHZ_ENFORCEMENT_FLAG }
    }

    /// Creates new instance of SystemPropertyAuthzEnforcementFlag for Android 15.
    #[allow(clippy::new_without_default)]
    pub fn new_for_a15() -> Self {
        Self { property_path: AUTHZ_ENFORCEMENT_FLAG_A15 }
    }

    fn property_path(&self) -> &'static str {
        self.property_path
    }
}

impl AuthzEnforcementFlag for SystemPropertyAuthzEnforcementFlag {
    #[instrument(name = "authz_perf::flag::get_enforcement_strategy", skip_all)]
    fn get_enforcement_strategy(&self) -> AuthzStrategy {
        get_enforcement_strategy_from_property(self.property_path(), read)
    }
}

/// Returns authz enforcement strategy read from `sdv.authz.enable` system property.
///
/// Returns `AuthzStrategy::PermissionsOnly` if flag is not set correctly, or error during
/// reading system property, or property does not exist.
///
/// Returns `AuthzStrategy::PermissionsOnly` or `AuthzStrategy::AclsOnly` in "user" build.
/// Other strategies are replaced with `AuthzStrategy::PermissionsOnly` in "user" build.
/// Assumes "user" build if failed to determine build type.
fn get_enforcement_strategy_from_property<F, E>(property_path: &str, read_fn: F) -> AuthzStrategy
where
    F: Fn(&str) -> Result<Option<String>, E>,
    E: std::error::Error + Send + Sync + std::fmt::Debug + 'static,
{
    const DEFAULT_ENFORCEMENT_STRATEGY: AuthzStrategy = AuthzStrategy::PermissionsOnly;

    let is_user_build = match is_user_build(&read_fn) {
        Ok(is_user_build) => is_user_build,
        Err(err) => {
            error!(
                r#"Failed to determine whether build type is "user": {err:?}. Assuming "user" build"#
            );
            true
        }
    };

    let _span = trace_span!("authz_perf::flag::is_enabled_by_system_property").entered();

    let strategy = match read_fn(property_path) {
        Ok(Some(value)) => match value.as_str() {
            // Property values mapped to AuthzStrategy enum
            "acls_only" => AuthzStrategy::AclsOnly,
            "permissions_only" => AuthzStrategy::PermissionsOnly,
            "lenient" => AuthzStrategy::Lenient,
            "strict" => AuthzStrategy::Strict,
            "disabled" => AuthzStrategy::Disabled,
            // Legacy property values
            "true" => AuthzStrategy::PermissionsOnly,
            "false" => AuthzStrategy::Disabled,
            _ => {
                error!(
                    r#"{property_path:?} system property has unexpected value: {value:?}. Defaulting to {DEFAULT_ENFORCEMENT_STRATEGY:?}"#
                );
                DEFAULT_ENFORCEMENT_STRATEGY
            }
        },
        Ok(None) => {
            error!(
                r#"{property_path:?} system property does not exist. Defaulting to {DEFAULT_ENFORCEMENT_STRATEGY:?}"#
            );
            DEFAULT_ENFORCEMENT_STRATEGY
        }
        Err(err) => {
            error!(
                r#"Error during reading {property_path:?} system property: {err:?}. Defaulting to {DEFAULT_ENFORCEMENT_STRATEGY:?}"#
            );
            DEFAULT_ENFORCEMENT_STRATEGY
        }
    };

    if is_user_build
        && strategy != AuthzStrategy::PermissionsOnly
        && strategy != AuthzStrategy::AclsOnly
    {
        AuthzStrategy::PermissionsOnly
    } else {
        strategy
    }
}

const RO_BUILD_TYPE_SYSTEM_PROPERTY: &str = "ro.build.type";

/// Returns whether build type is `user`.
#[instrument(name = "authz_perf::flag::is_user_build", skip_all)]
fn is_user_build<F, E>(read_fn: F) -> Result<bool, anyhow::Error>
where
    F: FnOnce(&str) -> Result<Option<String>, E>,
    E: std::error::Error + Send + Sync + std::fmt::Debug + 'static,
{
    match read_fn(RO_BUILD_TYPE_SYSTEM_PROPERTY) {
        Ok(Some(value)) => match value.as_str() {
            "user" => Ok(true),
            _ => Ok(false),
        },
        Ok(None) => {
            Err(anyhow!("{:?} system property does not exist", RO_BUILD_TYPE_SYSTEM_PROPERTY))
        }
        Err(err) => Err(anyhow::Error::new(err).context(format!(
            "Error during reading {RO_BUILD_TYPE_SYSTEM_PROPERTY:?} system property"
        ))),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    const VALID_PROPERTY_VALUES: &[&str] =
        &["acls_only", "permissions_only", "lenient", "strict", "disabled", "true", "false"];

    #[derive(Debug, Clone)]
    struct TestError(&'static str);

    impl std::fmt::Display for TestError {
        fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
            write!(f, "{}", self.0)
        }
    }

    impl std::error::Error for TestError {}

    // Unified helper function so the type doesn't have to be spelled out.
    fn mock_prop_result(
        res: Result<Option<&str>, &'static str>,
    ) -> Result<Option<String>, TestError> {
        match res {
            Ok(Some(s)) => Ok(Some(s.to_string())),
            Ok(None) => Ok(None),
            Err(e) => Err(TestError(e)),
        }
    }

    // Test helper dynamically constructs a mock `read` closure to inject into `get_enforcement_strategy_from_property`.
    fn get_enforcement_strategy(
        build_prop_result: Result<Option<String>, TestError>,
        authz_prop_result: Result<Option<String>, TestError>,
    ) -> AuthzStrategy {
        let read_fn = move |path: &str| -> Result<Option<String>, TestError> {
            if path == RO_BUILD_TYPE_SYSTEM_PROPERTY {
                build_prop_result.clone()
            } else {
                authz_prop_result.clone()
            }
        };

        get_enforcement_strategy_from_property("arbitrary.property.path", read_fn)
    }

    #[test]
    fn test_permissions_only_for_all_authz_property_values_except_acls_only_in_user_builds() {
        let user_build = mock_prop_result(Ok(Some("user")));

        for &value in VALID_PROPERTY_VALUES {
            if value == "acls_only" {
                continue;
            }
            let authz_prop_value = mock_prop_result(Ok(Some(value)));

            let strategy = get_enforcement_strategy(user_build.clone(), authz_prop_value);
            assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
        }
    }

    #[test]
    fn test_permissions_only_for_all_authz_property_values_except_acls_only_on_build_prop_read_error()
     {
        let build_prop_read_error = mock_prop_result(Err("unknown build type error"));

        for &value in VALID_PROPERTY_VALUES {
            if value == "acls_only" {
                continue;
            }
            let authz_prop_value = mock_prop_result(Ok(Some(value)));

            let strategy =
                get_enforcement_strategy(build_prop_read_error.clone(), authz_prop_value);
            assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
        }
    }

    #[test]
    fn test_permissions_only_for_all_authz_property_values_except_acls_only_on_missing_build_prop()
    {
        let missing_build_prop = mock_prop_result(Ok(None));

        for &value in VALID_PROPERTY_VALUES {
            if value == "acls_only" {
                continue;
            }
            let authz_prop_value = mock_prop_result(Ok(Some(value)));

            let strategy = get_enforcement_strategy(missing_build_prop.clone(), authz_prop_value);
            assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
        }
    }

    #[test]
    fn test_acls_only_can_be_set_by_authz_property_value_in_user_build() {
        let user_build = mock_prop_result(Ok(Some("user")));
        let acls_only = mock_prop_result(Ok(Some("acls_only")));

        let strategy = get_enforcement_strategy(user_build, acls_only);
        assert_eq!(strategy, AuthzStrategy::AclsOnly);
    }

    #[test]
    fn test_acls_only_can_be_set_by_authz_property_value_on_build_prop_read_error() {
        let build_prop_read_error = mock_prop_result(Err("unknown build type error"));
        let acls_only = mock_prop_result(Ok(Some("acls_only")));

        let strategy = get_enforcement_strategy(build_prop_read_error, acls_only);
        assert_eq!(strategy, AuthzStrategy::AclsOnly);
    }

    #[test]
    fn test_acls_only_can_be_set_by_authz_property_value_on_missing_build_prop() {
        let missing_build_prop = mock_prop_result(Ok(None));
        let acls_only = mock_prop_result(Ok(Some("acls_only")));

        let strategy = get_enforcement_strategy(missing_build_prop, acls_only);
        assert_eq!(strategy, AuthzStrategy::AclsOnly);
    }

    #[test]
    fn test_permissions_only_in_user_builds_on_missing_authz_prop() {
        let user_build = mock_prop_result(Ok(Some("user")));
        let missing_aithz_prop = mock_prop_result(Ok(None));

        let strategy = get_enforcement_strategy(user_build, missing_aithz_prop);
        assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
    }

    #[test]
    fn test_permissions_only_in_user_builds_on_authz_prop_read_error() {
        let user_build = mock_prop_result(Ok(Some("user")));
        let authz_prop_read_err = mock_prop_result(Err("property read error"));

        let strategy = get_enforcement_strategy(user_build, authz_prop_read_err);
        assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
    }

    #[test]
    fn test_permissions_only_in_non_user_builds_on_authz_prop_read_error() {
        let non_user_build = mock_prop_result(Ok(Some("userdebug")));
        let property_read_err = mock_prop_result(Err("property read error"));

        let strategy = get_enforcement_strategy(non_user_build, property_read_err);
        assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
    }

    #[test]
    fn test_permissions_only_in_non_user_builds_on_missing_authz_prop() {
        let non_user_build = mock_prop_result(Ok(Some("userdebug")));
        let missing_property_value = mock_prop_result(Ok(None));

        let strategy = get_enforcement_strategy(non_user_build, missing_property_value);
        assert_eq!(strategy, AuthzStrategy::PermissionsOnly);
    }

    #[test]
    fn test_strategy_is_set_to_authz_prop_value_in_non_user_builds() {
        let non_user_build = mock_prop_result(Ok(Some("userdebug")));

        let authz_strategy_property_values = [
            ("acls_only", AuthzStrategy::AclsOnly),
            ("permissions_only", AuthzStrategy::PermissionsOnly),
            ("lenient", AuthzStrategy::Lenient),
            ("strict", AuthzStrategy::Strict),
            ("disabled", AuthzStrategy::Disabled),
            ("true", AuthzStrategy::PermissionsOnly),
            ("false", AuthzStrategy::Disabled),
        ];

        for (property_value, property_enum_value) in authz_strategy_property_values {
            let valid_property_value = mock_prop_result(Ok(Some(property_value)));
            let strategy = get_enforcement_strategy(non_user_build.clone(), valid_property_value);
            assert_eq!(strategy, property_enum_value);
        }
    }
}
