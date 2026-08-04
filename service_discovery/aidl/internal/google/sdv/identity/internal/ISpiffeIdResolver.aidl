// Copyright (C) 2026 The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

package google.sdv.identity.internal;

interface ISpiffeIdResolver {
    /**
     * Returns the path of the process-level SPIFFE ID associated with the given (UID, PID).
     *
     * Only the path part is needed, given the trust domain (URI Authority) is the local VM.
     *
     * Note that for authorization decisions the AID-level SPIFFE ID should be used instead,
     * which can be derived from the process-level one by dropping the last path component.
     *
     * Process-level SPIFFE IDs are used when there's a need to address a particular process of
     * an AID and can be used as a drop-in replacement for Service FQINs (which are also
     * process-level identities).
     *
     * Throws an EX_ILLEGAL_ARGUMENT binder exception if the provided UID is unknown.
     *
     * Format:
     *
     * [<identity_provider>, <identity_specific_components>...]
     *
     * Where the following identity providers are defined:
     *
     * System AIDs
     * ===========
     *
     * ["sys", <username>, <pid>]
     *
     * Example:
     *
     * getPathFromUidPid(1000, 42) will return
     * ["sys", "system", "42"]
     * representing the path /sys/system/42
     * as the UID 1000 is AID_SYSTEM.
     *
     * Lifecycle Manager
     * =================
     *
     * ["lcm", <sdv_package_name>, <bundle_name>, <instance_name>]
     *
     * Example:
     *
     * ["lcm", "com.android.sdv.cluster", "InfoProvider", "instance1" ]
     * representing the path /lcm/com.android.sdv.cluster/InfoProvider/instance1.
     *
     * If the local VM name is, "cdc", this will yield:
     * The process-level SPIFFE ID:
     * spiffe://cdc/lcm/com.android.sdv.cluster/InfoProvider/instance1
     *
     * Which can be used to derive the Service FQIN:
     * cdc:com.android.sdv.cluster.InfoProvider/instance1
     *
     * And the AID-level SPIFFE ID (used for authorization and other security-related
     * decisions):
     * spiffe://cdc/lcm/com.android.sdv.cluster/InfoProvider
     *
     * Package Manager
     * ===============
     *
     * Android applications with own user:
     *
     * ["pm", <package_name>, <user_profile_index>, <pid>]
     *
     * Android applications running under a shared user ID:
     *
     * ["pm-sui", <shared_user_id>, <user_profile_index>, <pid>]
     *
     * Examples:
     *
     * ["pm", "com.google.android.apps.maps", "u0", "3246"]
     * representing the path /pm/com.google.android.apps.maps/u0/3246
     * for the app com.google.android.apps.maps running under the primary user profile.
     *
     * ["pm-sui", "com.example.myuser", "u1", "1234"]
     * representing the path /pm-sui/com.example.myuser/u1/1234
     * for a process running under the shared user ID com.example.myuser.
     *
     */
    String[] getPathFromUidPid(long uid, long pid);
}
