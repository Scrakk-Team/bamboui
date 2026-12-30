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

// XDG Desktop Portal file chooser helper tests: sender/request path escaping,
// handle_token generation, file URI to path conversion, OpenFile options
// variant layout and Request::Response parsing. No live portal is needed.

#include "platform/linux/file_portal.hpp"

#include <gio/gio.h>

#include <cstdio>
#include <string>
#include <string_view>

using namespace bamboo::platform::linux_portal;

namespace {

int g_failures = 0;

void check(bool ok, const char* what) {
    if (!ok) {
        ++g_failures;
        std::printf("FAIL: %s\n", what);
    }
}

void test_sender_and_request_path() {
    check(portal_sender_token(":1.42") == "1_42",
          "sender token strips ':' and replaces '.' with '_'");
    check(portal_sender_token(":1.0") == "1_0",
          "sender token handles multiple dots");
    check(portal_sender_token(":1") == "1",
          "sender token handles names without dots");
    check(portal_sender_token("") == "_",
          "sender token stays a valid non-empty path element");
    check(portal_sender_token(":1.2.3") == "1_2_3",
          "sender token replaces every dot");
    check(request_object_path(":1.42", "bamboo_pick_7_0") ==
              "/org/freedesktop/portal/desktop/request/1_42/bamboo_pick_7_0",
          "request path uses predicted portal request prefix and escaped sender");

    const std::string token_a = make_handle_token();
    const std::string token_b = make_handle_token();
    check(!token_a.empty(), "generated handle token is non-empty");
    check(token_a != token_b, "generated handle tokens are unique");
    bool valid_chars = true;
    for (const char c : token_a) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                        (c >= '0' && c <= '9') || c == '_';
        if (!ok) valid_chars = false;
    }
    check(valid_chars, "generated handle token is a valid D-Bus path element");
}

void test_file_uri_to_path() {
    const auto plain = file_uri_to_path("file:///home/user/scene.sef");
    check(plain.has_value() && *plain == "/home/user/scene.sef",
          "basic file:// URI converts to a local path");

    const auto encoded = file_uri_to_path(
        "file:///tmp/with%20space/f%C3%A1cil%231.sef");
    check(encoded.has_value() &&
              *encoded == "/tmp/with space/f\xC3\xA1" "cil#1.sef",
          "percent-encoded file URI is decoded via g_filename_from_uri");

    const auto root = file_uri_to_path("file:///");
    check(root.has_value() && *root == "/", "root file URI converts to '/'");

    check(!file_uri_to_path("https://example.com/scene.sef").has_value(),
          "non-file URI yields nullopt");
    check(!file_uri_to_path("not a uri").has_value(),
          "malformed URI yields nullopt");
    check(!file_uri_to_path("").has_value(), "empty URI yields nullopt");
}

void test_open_file_options() {
    GVariant* options =
        g_variant_ref_sink(build_open_file_options("token_1", "Scenes", "*.sef"));
    check(g_variant_is_of_type(options, G_VARIANT_TYPE("a{sv}")),
          "options variant is an a{sv} dictionary");

    GVariant* token =
        g_variant_lookup_value(options, "handle_token", G_VARIANT_TYPE_STRING);
    check(token != nullptr &&
              std::string_view(g_variant_get_string(token, nullptr)) == "token_1",
          "options include handle_token string");
    if (token != nullptr) g_variant_unref(token);

    GVariant* multiple =
        g_variant_lookup_value(options, "multiple", G_VARIANT_TYPE_BOOLEAN);
    check(multiple != nullptr && !g_variant_get_boolean(multiple),
          "options include multiple=false");
    if (multiple != nullptr) g_variant_unref(multiple);

    GVariant* filters =
        g_variant_lookup_value(options, "filters", G_VARIANT_TYPE("a(sas)"));
    check(filters != nullptr && g_variant_n_children(filters) == 1,
          "options include one filter when pattern is non-empty");
    if (filters != nullptr) {
        GVariant* filter = g_variant_get_child_value(filters, 0);
        GVariant* name = g_variant_get_child_value(filter, 0);
        GVariant* patterns = g_variant_get_child_value(filter, 1);
        check(g_strcmp0(g_variant_get_string(name, nullptr), "Scenes") == 0,
              "filter carries filter_name");
        check(g_variant_n_children(patterns) == 1,
              "filter carries one pattern");
        GVariant* pattern = g_variant_get_child_value(patterns, 0);
        check(g_strcmp0(g_variant_get_string(pattern, nullptr), "*.sef") == 0,
              "filter carries pattern glob");
        g_variant_unref(pattern);
        g_variant_unref(patterns);
        g_variant_unref(name);
        g_variant_unref(filter);
        g_variant_unref(filters);
    }
    g_variant_unref(options);

    GVariant* no_filter =
        g_variant_ref_sink(build_open_file_options("token_2", "Scenes", ""));
    GVariant* no_filters =
        g_variant_lookup_value(no_filter, "filters", G_VARIANT_TYPE("a(sas)"));
    check(no_filters == nullptr, "options omit filters when pattern is empty");
    if (no_filters != nullptr) g_variant_unref(no_filters);
    g_variant_unref(no_filter);
}

GVariant* make_results(const char* const* uris, gssize count) {
    GVariantBuilder builder;
    g_variant_builder_init(&builder, G_VARIANT_TYPE("a{sv}"));
    if (uris != nullptr) {
        g_variant_builder_add(&builder, "{sv}", "uris",
                              g_variant_new_strv(uris, count));
    }
    return g_variant_ref_sink(g_variant_builder_end(&builder));
}

void test_parse_response() {
    {
        const char* uris[] = {"file:///tmp/one%20file.sef"};
        GVariant* results = make_results(uris, 1);
        const auto parsed = parse_response(0, results);
        check(parsed.has_value() && *parsed == "/tmp/one file.sef",
              "success response returns first URI as local path");
        g_variant_unref(results);
    }
    {
        const char* uris[] = {"file:///tmp/first.sef", "file:///tmp/second.sef"};
        GVariant* results = make_results(uris, 2);
        const auto parsed = parse_response(0, results);
        check(parsed.has_value() && *parsed == "/tmp/first.sef",
              "success response uses the first URI when several are present");
        g_variant_unref(results);
    }
    {
        const char* uris[] = {"file:///tmp/one.sef"};
        GVariant* results = make_results(uris, 1);
        check(!parse_response(1, results).has_value(),
              "cancelled response (1) yields nullopt");
        check(!parse_response(2, results).has_value(),
              "other/error response (2) yields nullopt");
        g_variant_unref(results);
    }
    {
        GVariant* results = make_results(nullptr, 0);
        check(!parse_response(0, results).has_value(),
              "success response without uris yields nullopt");
        g_variant_unref(results);
    }
    {
        const char* uris[] = {"https://example.com/a.sef"};
        GVariant* results = make_results(uris, 1);
        check(!parse_response(0, results).has_value(),
              "success response with non-file URI yields nullopt");
        g_variant_unref(results);
    }
    check(!parse_response(0, nullptr).has_value(),
          "null results variant yields nullopt");
}

} // namespace

int main() {
    test_sender_and_request_path();
    test_file_uri_to_path();
    test_open_file_options();
    test_parse_response();
    if (g_failures != 0) {
        std::printf("%d file portal test(s) failed\n", g_failures);
        return 1;
    }
    std::printf("file portal tests passed\n");
    return 0;
}
