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

#include "file_portal.hpp"

#if defined(__linux__) && defined(BAMBOO_HAVE_GIO)

#include <atomic>
#include <cstdint>
#include <utility>

#include <unistd.h>

namespace bamboo::platform::linux_portal {

namespace {

constexpr const char* kPortalBusName = "org.freedesktop.portal.Desktop";
constexpr const char* kPortalObjectPath = "/org/freedesktop/portal/desktop";
constexpr const char* kFileChooserInterface =
    "org.freedesktop.portal.FileChooser";
constexpr const char* kRequestInterface = "org.freedesktop.portal.Request";
constexpr const char* kResponseMember = "Response";
constexpr gint kOpenFileTimeoutMs = 10000;
constexpr guint kResponseTimeoutSeconds = 120;

bool is_path_element_char(char c) {
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9') || c == '_';
}

struct PortalWaitState {
    std::atomic<int> refs{1};
    gboolean done = FALSE;
    std::optional<std::string> result;
    GMainLoop* loop = nullptr;
};

void retain_state(PortalWaitState* state) {
    state->refs.fetch_add(1, std::memory_order_relaxed);
}

void release_state(PortalWaitState* state) {
    if (state->refs.fetch_sub(1, std::memory_order_acq_rel) == 1) {
        delete state;
    }
}

void destroy_state(gpointer data) {
    release_state(static_cast<PortalWaitState*>(data));
}

void finish_wait(PortalWaitState* state) {
    state->done = TRUE;
    if (state->loop != nullptr) g_main_loop_quit(state->loop);
}

void on_response_signal(GDBusConnection* /*connection*/,
                        const gchar* /*sender_name*/,
                        const gchar* /*object_path*/,
                        const gchar* /*interface_name*/,
                        const gchar* /*signal_name*/,
                        GVariant* parameters,
                        gpointer user_data) {
    auto* state = static_cast<PortalWaitState*>(user_data);
    if (state == nullptr || state->done) return;

    guint32 response = 2;
    std::optional<std::string> result;
    if (parameters != nullptr &&
        g_variant_is_of_type(parameters, G_VARIANT_TYPE("(ua{sv})"))) {
        GVariant* results = nullptr;
        g_variant_get(parameters, "(u@a{sv})", &response, &results);
        result = parse_response(response, results);
        if (results != nullptr) g_variant_unref(results);
    }

    state->result = std::move(result);
    finish_wait(state);
}

gboolean on_timeout(gpointer user_data) {
    auto* state = static_cast<PortalWaitState*>(user_data);
    if (state == nullptr) return G_SOURCE_REMOVE;
    finish_wait(state);
    return G_SOURCE_REMOVE;
}

guint subscribe_response(GDBusConnection* connection,
                         const std::string& object_path,
                         PortalWaitState* state) {
    if (object_path.empty()) return 0;
    retain_state(state);
    const guint id = g_dbus_connection_signal_subscribe(
        connection, kPortalBusName, kRequestInterface, kResponseMember,
        object_path.c_str(), nullptr, G_DBUS_SIGNAL_FLAGS_NONE,
        on_response_signal, state, destroy_state);
    if (id == 0) release_state(state);
    return id;
}

} // namespace

std::string portal_sender_token(std::string_view unique_bus_name) {
    if (!unique_bus_name.empty() && unique_bus_name.front() == ':') {
        unique_bus_name.remove_prefix(1);
    }
    std::string token;
    token.reserve(unique_bus_name.size());
    for (const char c : unique_bus_name) {
        token.push_back(is_path_element_char(c) ? c : '_');
    }
    if (token.empty()) token = "_";
    return token;
}

std::string request_object_path(std::string_view unique_bus_name,
                                std::string_view handle_token) {
    std::string path = "/org/freedesktop/portal/desktop/request/";
    path += portal_sender_token(unique_bus_name);
    path += '/';
    path.append(handle_token);
    return path;
}

std::string make_handle_token() {
    static std::atomic<uint64_t> counter{0};
    const uint64_t sequence = counter.fetch_add(1, std::memory_order_relaxed);
    return "bamboo_pick_" +
           std::to_string(static_cast<long long>(::getpid())) + "_" +
           std::to_string(static_cast<unsigned long long>(sequence));
}

std::optional<std::string> file_uri_to_path(std::string_view uri) {
    if (uri.empty() || uri.find('\0') != std::string_view::npos) {
        return std::nullopt;
    }
    const std::string uri_text(uri);
    GError* error = nullptr;
    gchar* filename = g_filename_from_uri(uri_text.c_str(), nullptr, &error);
    if (error != nullptr) g_error_free(error);
    if (filename == nullptr) return std::nullopt;
    std::string path(filename);
    g_free(filename);
    return path;
}

GVariant* build_open_file_options(std::string_view handle_token,
                                  std::string_view filter_name,
                                  std::string_view pattern) {
    GVariantBuilder options;
    g_variant_builder_init(&options, G_VARIANT_TYPE("a{sv}"));

    const std::string token_text(handle_token);
    g_variant_builder_add(&options, "{sv}", "handle_token",
                          g_variant_new_string(token_text.c_str()));
    g_variant_builder_add(&options, "{sv}", "multiple",
                          g_variant_new_boolean(FALSE));

    if (!pattern.empty()) {
        const std::string name_text(filter_name);
        const std::string pattern_text(pattern);

        GVariantBuilder patterns;
        g_variant_builder_init(&patterns, G_VARIANT_TYPE("as"));
        g_variant_builder_add(&patterns, "s", pattern_text.c_str());

        GVariantBuilder filter;
        g_variant_builder_init(&filter, G_VARIANT_TYPE("(sas)"));
        g_variant_builder_add(&filter, "s", name_text.c_str());
        g_variant_builder_add_value(&filter, g_variant_builder_end(&patterns));

        GVariantBuilder filters;
        g_variant_builder_init(&filters, G_VARIANT_TYPE("a(sas)"));
        g_variant_builder_add_value(&filters, g_variant_builder_end(&filter));

        g_variant_builder_add(&options, "{sv}", "filters",
                              g_variant_builder_end(&filters));
    }

    return g_variant_builder_end(&options);
}

std::optional<std::string> parse_response(guint32 response, GVariant* results) {
    if (response != 0 || results == nullptr ||
        !g_variant_is_of_type(results, G_VARIANT_TYPE("a{sv}"))) {
        return std::nullopt;
    }
    GVariant* uris =
        g_variant_lookup_value(results, "uris", G_VARIANT_TYPE("as"));
    if (uris == nullptr) return std::nullopt;

    std::optional<std::string> selected;
    if (g_variant_n_children(uris) > 0) {
        GVariant* first = g_variant_get_child_value(uris, 0);
        if (first != nullptr && g_variant_is_of_type(first, G_VARIANT_TYPE_STRING)) {
            gsize length = 0;
            const gchar* uri = g_variant_get_string(first, &length);
            if (uri != nullptr) {
                selected = file_uri_to_path(std::string_view(uri, length));
            }
        }
        if (first != nullptr) g_variant_unref(first);
    }
    g_variant_unref(uris);
    return selected;
}

std::optional<std::string> pick_file(std::string_view filter_name,
                                     std::string_view pattern) {
    GError* error = nullptr;
    GDBusConnection* connection =
        g_bus_get_sync(G_BUS_TYPE_SESSION, nullptr, &error);
    if (connection == nullptr) {
        if (error != nullptr) g_error_free(error);
        return std::nullopt;
    }

    const gchar* unique_name = g_dbus_connection_get_unique_name(connection);
    if (unique_name == nullptr) {
        g_object_unref(connection);
        return std::nullopt;
    }

    const std::string handle_token = make_handle_token();
    const std::string expected_path =
        request_object_path(unique_name, handle_token);

    GMainContext* context = g_main_context_new();
    g_main_context_push_thread_default(context);
    GMainLoop* loop = g_main_loop_new(context, FALSE);

    auto* state = new PortalWaitState();
    state->loop = loop;

    const guint expected_subscription =
        subscribe_response(connection, expected_path, state);
    if (expected_subscription == 0) {
        state->loop = nullptr;
        g_main_loop_unref(loop);
        g_main_context_pop_thread_default(context);
        g_main_context_unref(context);
        release_state(state);
        g_object_unref(connection);
        return std::nullopt;
    }

    GVariantBuilder args;
    g_variant_builder_init(&args, G_VARIANT_TYPE("(sa{sv})"));
    g_variant_builder_add(&args, "s", "");
    g_variant_builder_add_value(
        &args, build_open_file_options(handle_token, filter_name, pattern));
    GVariant* args_value = g_variant_ref_sink(g_variant_builder_end(&args));

    error = nullptr;
    GVariant* reply = g_dbus_connection_call_sync(
        connection, kPortalBusName, kPortalObjectPath, kFileChooserInterface,
        "OpenFile", args_value, G_VARIANT_TYPE("(o)"), G_DBUS_CALL_FLAGS_NONE,
        kOpenFileTimeoutMs, nullptr, &error);
    g_variant_unref(args_value);
    if (error != nullptr) g_error_free(error);

    const bool call_succeeded = reply != nullptr;
    guint returned_subscription = 0;
    if (call_succeeded) {
        const gchar* returned_path_cstr = nullptr;
        g_variant_get(reply, "(o)", &returned_path_cstr);
        const std::string returned_path =
            returned_path_cstr != nullptr ? returned_path_cstr : "";
        g_variant_unref(reply);
        reply = nullptr;
        if (!returned_path.empty() && returned_path != expected_path) {
            returned_subscription =
                subscribe_response(connection, returned_path, state);
        }
    }

    GSource* timeout_source = nullptr;
    if (call_succeeded) {
        timeout_source = g_timeout_source_new_seconds(kResponseTimeoutSeconds);
        g_source_set_callback(timeout_source, on_timeout, state, nullptr);
        if (g_source_attach(timeout_source, context) == 0) {
            g_source_destroy(timeout_source);
            g_source_unref(timeout_source);
            timeout_source = nullptr;
            finish_wait(state);
        }
    } else {
        finish_wait(state);
    }

    if (!state->done) {
        g_main_loop_run(loop);
    }

    std::optional<std::string> result = state->result;
    state->loop = nullptr;

    if (timeout_source != nullptr) {
        g_source_destroy(timeout_source);
        g_source_unref(timeout_source);
    }
    if (expected_subscription != 0) {
        g_dbus_connection_signal_unsubscribe(connection, expected_subscription);
    }
    if (returned_subscription != 0) {
        g_dbus_connection_signal_unsubscribe(connection, returned_subscription);
    }
    g_main_loop_unref(loop);
    g_main_context_pop_thread_default(context);
    g_main_context_unref(context);
    release_state(state);
    g_object_unref(connection);
    return result;
}

} // namespace bamboo::platform::linux_portal

#else

namespace bamboo::platform::linux_portal {}

#endif
