// Copyright 2026 BamboUI Contributors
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
//
// SPDX-License-Identifier: Apache-2.0

#pragma once

#include <optional>
#include <string>
#include <string_view>

#if defined(__linux__) && defined(BAMBOO_HAVE_GIO)
#include <gio/gio.h>
#endif

namespace bamboo::platform::linux_portal {

#if defined(__linux__) && defined(BAMBOO_HAVE_GIO)

// Escapes a D-Bus unique name into the path element used by the XDG portal's
// request object paths: strip the leading ':' and replace invalid characters
// (notably '.') with '_'.
[[nodiscard]] std::string portal_sender_token(std::string_view unique_bus_name);

// Predicts the portal request object path for a handle_token:
// /org/freedesktop/portal/desktop/request/<sender_without_dots>/<handle_token>
[[nodiscard]] std::string request_object_path(std::string_view unique_bus_name,
                                              std::string_view handle_token);

// Generates a valid, unique-per-process handle_token (object path element).
[[nodiscard]] std::string make_handle_token();

// Converts a file:// URI to a local filesystem path using g_filename_from_uri.
// Returns nullopt for non-file, non-local or malformed URIs.
[[nodiscard]] std::optional<std::string> file_uri_to_path(std::string_view uri);

// Builds the OpenFile options dictionary (a{sv}) with handle_token,
// multiple=false and, when pattern is non-empty, filters=[(filter_name,
// [pattern])]. The returned GVariant has a floating reference.
[[nodiscard]] GVariant* build_open_file_options(std::string_view handle_token,
                                                std::string_view filter_name,
                                                std::string_view pattern);

// Interprets an org.freedesktop.portal.Request::Response body. On success (0)
// returns the local path of the first URI in the "uris" option; cancel (1),
// other (2) and malformed results yield nullopt.
[[nodiscard]] std::optional<std::string> parse_response(guint32 response,
                                                        GVariant* results);

// Shows the XDG Desktop Portal file chooser synchronously and waits for the
// Request::Response signal (bounded timeout). Returns the selected local path,
// or nullopt when cancelled, unavailable, failed or timed out.
[[nodiscard]] std::optional<std::string> pick_file(std::string_view filter_name,
                                                   std::string_view pattern);

#endif

} // namespace bamboo::platform::linux_portal
