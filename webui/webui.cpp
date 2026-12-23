/******************************************************************************
 *
 * Project:  OpenCPN plugin libraries
 * Purpose:  Touch friendly pages for plugins on Android
 * Author:   Pavel Kalian
 *
 ******************************************************************************
 *   Copyright (C) 2026 by Pavel Kalian
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, version 3, or (at your option) any later
 * version of the license.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 ******************************************************************************/

#include "webui.h"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <random>
#include <strings.h>

#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#ifdef __ANDROID__
#include <QtAndroidExtras/QAndroidJniEnvironment>
#include <QtAndroidExtras/QAndroidJniObject>
#else
#include <wx/utils.h>
#endif
#include <wx/intl.h>

namespace webui {

/// The page, generated from webui.html
extern const char* const kPage;

namespace {

    /// Longest accepted request header
    constexpr size_t kMaxHeader = 16 * 1024;
    /// Longest accepted request body
    constexpr size_t kMaxBody = 4 * 1024 * 1024;
    /// Longest silence tolerated in a connection
    constexpr int kTimeoutMs = 2000;
    /// How often a waiting thread checks whether it should finish
    constexpr int kSliceMs = 100;

    /// Texts of the page and their translations. Plugins translate them by
    /// listing this file in their po/POTFILES.in.
    ///
    /// \return JSON object in UTF-8
    std::string Strings()
    {
        std::string json;
        const auto add = [&json](const char* key, const wxString& text) {
            json
                += std::string(json.empty() ? "{" : ",") + "\"" + key + "\":\"";
            for (const char c : std::string(text.ToUTF8().data())) {
                if (c == '"' || c == '\\') {
                    json += '\\';
                }
                json += static_cast<unsigned char>(c) < ' ' ? ' ' : c;
            }
            json += '"';
        };
        add("Back", _("Back"));
        add("Cancel", _("Cancel"));
        add("Close", _("Close"));
        add("Could not save, please return to OpenCPN and try again.",
            _("Could not save, please return to OpenCPN and try again."));
        add("Delete", _("Delete"));
        add("Discard", _("Discard"));
        add("Move down", _("Move down"));
        add("Move up", _("Move up"));
        add("Nothing here yet", _("Nothing here yet"));
        add("Press Back to return to OpenCPN.",
            _("Press Back to return to OpenCPN."));
        add("Save", _("Save"));
        add("Save and close", _("Save and close"));
        add("Saved", _("Saved"));
        add("Unnamed", _("Unnamed"));
        add("Unsaved changes", _("Unsaved changes"));
        return json + "}";
    }

    /// Get the page in the colors matching OpenCPN
    ///
    /// \param scheme Value of PI_ColorScheme, this library does not depend on
    /// the plugin API
    /// \return The page
    std::string ThemedPage(int scheme)
    {
        static const std::string light = "data-theme=\"light\"";
        std::string page = kPage;
        if (scheme == 2 || scheme == 3) {
            page.replace(page.find(light), light.size(),
                scheme == 2 ? "data-theme=\"dusk\"" : "data-theme=\"night\"");
        }
        return page;
    }

    /// Send a complete response
    ///
    /// \param fd Connected socket
    /// \param status Status code and text
    /// \param type Content type
    /// \param body Content
    void Reply(
        int fd, const char* status, const char* type, const std::string& body)
    {
        const std::string out = std::string("HTTP/1.1 ") + status
            + "\r\nContent-Type: " + type
            + "; charset=utf-8\r\nContent-Length: "
            + std::to_string(body.size())
            + "\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff"
              "\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n"
            + body;
        size_t sent = 0;
        while (sent < out.size()) {
            const ssize_t n
                = send(fd, out.data() + sent, out.size() - sent, MSG_NOSIGNAL);
            if (n <= 0) {
                return;
            }
            sent += static_cast<size_t>(n);
        }
    }

#ifdef __ANDROID__
    /// Clear a pending Java exception
    ///
    /// \return true if there was one
    bool ClearException()
    {
        QAndroidJniEnvironment env;
        if (!env->ExceptionCheck()) {
            return false;
        }
        env->ExceptionClear();
        return true;
    }

    /// Get the main window of OpenCPN
    ///
    /// \return The Java object, may be invalid
    QAndroidJniObject MainActivity()
    {
        return QAndroidJniObject::callStaticObjectMethod(
            "org/qtproject/qt5/android/QtNative", "activity",
            "()Landroid/app/Activity;");
    }
#endif

    /// Close the web view by bringing the main window of OpenCPN, which is
    /// below it, to the front. The page itself has no way to do it.
    ///
    /// \return false if not possible
    bool ReturnToOpenCPN()
    {
#ifdef __ANDROID__
        const QAndroidJniObject activity = MainActivity();
        if (activity.isValid()) {
            const QAndroidJniObject intent("android/content/Intent");
            const QAndroidJniObject cls
                = activity.callObjectMethod("getClass", "()Ljava/lang/Class;");
            intent.callObjectMethod("setClass",
                "(Landroid/content/Context;Ljava/lang/Class;)"
                "Landroid/content/Intent;",
                activity.object(), cls.object());
            // FLAG_ACTIVITY_CLEAR_TOP | FLAG_ACTIVITY_SINGLE_TOP
            intent.callObjectMethod("setFlags", "(I)Landroid/content/Intent;",
                jint(0x04000000 | 0x20000000));
            activity.callMethod<void>("startActivity",
                "(Landroid/content/Intent;)V", intent.object());
            return !ClearException();
        }
        ClearException();
#endif
        return false;
    }

    /// Get the length of the body announced by a request header
    ///
    /// \param header The header including the final empty line
    /// \return The length, 0 if missing
    size_t ContentLength(const std::string& header)
    {
        static const char name[] = "\r\nContent-Length:";
        for (size_t p = header.find("\r\n"); p != std::string::npos;
            p = header.find("\r\n", p + 2)) {
            if (strncasecmp(header.c_str() + p, name, sizeof(name) - 1) == 0) {
                return std::strtoul(
                    header.c_str() + p + sizeof(name) - 1, nullptr, 10);
            }
        }
        return 0;
    }

} // namespace

Page::~Page() { Stop(); }

void Page::Stop()
{
    m_stop = true;
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

std::string Page::Start(const std::string& form, const std::string& extra_js,
    SaveCallback on_save, QueryCallback on_query)
{
    Stop();
    const int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) {
        return {};
    }
    sockaddr_in addr {};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t len = sizeof(addr);
    auto* sa = reinterpret_cast<sockaddr*>(&addr);
    if (bind(fd, sa, len) != 0 || listen(fd, 8) != 0
        || getsockname(fd, sa, &len) != 0) {
        close(fd);
        return {};
    }
    std::random_device random;
    Session session { "/", ThemedPage(m_scheme), form, extra_js, Strings(),
        "null", std::move(on_save), std::move(on_query) };
    for (int i = 0; i < 32; ++i) {
        session.prefix += "0123456789abcdef"[random() % 16];
    }
    session.prefix += '/';
    const std::string url = "http://127.0.0.1:"
        + std::to_string(ntohs(addr.sin_port)) + session.prefix;
    m_stop = false;
    m_thread = std::thread(&Page::Serve, this, fd, std::move(session));
    return url;
}

bool Page::Open(const std::string& form, const std::string& extra_js,
    SaveCallback on_save, QueryCallback on_query)
{
    const std::string url
        = Start(form, extra_js, std::move(on_save), std::move(on_query));
    if (url.empty()) {
        return false;
    }
#ifdef __ANDROID__
    // Start the web view of OpenCPN with a plain intent. The Java methods and
    // C++ functions wrapping it differ between OpenCPN 5.14.0 and 5.14.2.
    const QAndroidJniObject activity = MainActivity();
    if (activity.isValid()) {
        const auto str = [](const std::string& s) {
            return QAndroidJniObject::fromString(QString::fromStdString(s));
        };
        const QAndroidJniObject intent("android/content/Intent");
        intent.callObjectMethod("setClassName",
            "(Landroid/content/Context;Ljava/lang/String;)"
            "Landroid/content/Intent;",
            activity.object(), str("org.opencpn.WebViewActivity").object());
        intent.callObjectMethod("putExtra",
            "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;",
            str("SelectedURL").object(), str(url).object());
        activity.callMethod<void>(
            "startActivity", "(Landroid/content/Intent;)V", intent.object());
        if (!ClearException()) {
            return true;
        }
    }
    ClearException();
#else
    if (wxLaunchDefaultBrowser(wxString::FromUTF8(url.c_str()))) {
        return true;
    }
#endif
    Stop();
    return false;
}

bool Page::WaitReadable(int fd, int timeout_ms) const
{
    for (int waited = 0; !m_stop && waited < timeout_ms; waited += kSliceMs) {
        pollfd p { fd, POLLIN, 0 };
        const int n = poll(&p, 1, kSliceMs);
        if (n != 0) {
            return n > 0;
        }
    }
    return false;
}

void Page::Serve(int listener, Session session)
{
    while (!m_stop) {
        if (!WaitReadable(listener, kTimeoutMs)) {
            continue;
        }
        const int fd = accept(listener, nullptr, nullptr);
        if (fd < 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(kSliceMs));
            continue;
        }
        const timeval tv { kTimeoutMs / 1000, 0 };
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        Handle(fd, session);
        // Closing with unread input would reset the connection and the browser
        // could lose the response
        shutdown(fd, SHUT_WR);
        char buf[4096];
        for (size_t drained = 0; drained < kMaxBody && WaitReadable(fd, 500);) {
            const ssize_t n = recv(fd, buf, sizeof(buf), 0);
            if (n <= 0) {
                break;
            }
            drained += static_cast<size_t>(n);
        }
        close(fd);
    }
    close(listener);
}

void Page::Handle(int fd, Session& session)
{
    std::string in;
    char buf[16 * 1024];
    size_t header = std::string::npos;
    size_t total = kMaxHeader;
    while (in.size() < total) {
        if (!WaitReadable(fd, kTimeoutMs)) {
            return;
        }
        const ssize_t n = recv(fd, buf, sizeof(buf), 0);
        if (n <= 0) {
            return;
        }
        in.append(buf, static_cast<size_t>(n));
        if (header == std::string::npos) {
            header = in.find("\r\n\r\n");
            if (header != std::string::npos) {
                header += 4;
                const size_t body = ContentLength(in.substr(0, header));
                if (body > kMaxBody) {
                    Reply(fd, "413 Payload Too Large", "text/plain", "");
                    return;
                }
                total = header + body;
            }
        }
    }
    if (header == std::string::npos) {
        Reply(fd, "431 Request Header Fields Too Large", "text/plain", "");
        return;
    }
    const std::string line = in.substr(0, in.find("\r\n"));
    const auto is = [&](const char* method, const char* name) {
        return line.rfind(method + (" " + session.prefix) + name + " HTTP/", 0)
            == 0;
    };
    if (is("GET", "")) {
        Reply(fd, "200 OK", "text/html", session.page);
    } else if (is("GET", "form.json")) {
        Reply(fd, "200 OK", "application/json", session.form);
    } else if (is("GET", "saved.json")) {
        Reply(fd, "200 OK", "application/json", session.saved);
    } else if (is("GET", "strings.json")) {
        Reply(fd, "200 OK", "application/json", session.strings);
    } else if (is("GET", "extra.js")) {
        Reply(fd, "200 OK", "text/javascript", session.extra_js);
    } else if (is("POST", "save")) {
        const std::string body = in.substr(header, total - header);
        session.saved = body;
        const SaveCallback on_save = session.on_save;
        CallAfter([on_save, body]() { on_save(body); });
        Reply(fd, "200 OK", "text/plain", "");
    } else if (session.on_query && is("POST", "query")) {
        Reply(fd, "200 OK", "application/json",
            session.on_query(in.substr(header, total - header)));
    } else if (is("POST", "close")) {
        Reply(fd, ReturnToOpenCPN() ? "200 OK" : "501 Not Implemented",
            "text/plain", "");
    } else {
        Reply(fd, "404 Not Found", "text/plain", "");
    }
}

} // namespace webui
