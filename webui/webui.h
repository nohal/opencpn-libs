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

#ifndef _OCPN_WEBUI_H_
#define _OCPN_WEBUI_H_

#include <atomic>
#include <functional>
#include <string>
#include <thread>

#include <wx/event.h>

/// Touch friendly pages for plugins, see README.md for the form format
namespace webui {

/// Called on the main thread with the edited values as JSON text
using SaveCallback = std::function<void(const std::string&)>;

/// Answers a question asked by the extra JavaScript. Receives and returns JSON
/// text. Called on the server thread while OpenCPN may be running, must not
/// touch the GUI nor throw.
using QueryCallback = std::function<std::string(const std::string&)>;

/// Serves a page generated from a JSON description on the
/// loopback interface and shows it in the web view of OpenCPN for Android.
///
/// OpenCPN is paused while the page is shown, so everything the page needs is
/// handed over before it opens and served from a separate thread.
class Page : public wxEvtHandler {
public:
    /// Constructor
    Page() = default;

    /// Destructor, stops the server and drops saves not delivered yet
    ~Page() override;

    /// Start serving the page and show it to the user. Returns immediately.
    ///
    /// \param form Description of the form, JSON text in UTF-8
    /// \param extra_js JavaScript with additional controls, may be empty
    /// \param on_save Receiver of the edited values, may be called repeatedly
    /// \param on_query Answers webui.query() of the extra JavaScript
    /// \return false if the page can't be shown
    bool Open(const std::string& form, const std::string& extra_js,
        SaveCallback on_save, QueryCallback on_query = {});

    /// Start serving the page without showing it. Replaces the page served
    /// before.
    ///
    /// \param form Description of the form, JSON text in UTF-8
    /// \param extra_js JavaScript with additional controls, may be empty
    /// \param on_save Receiver of the edited values, may be called repeatedly
    /// \param on_query Answers webui.query() of the extra JavaScript
    /// \return URL of the page, empty on failure
    std::string Start(const std::string& form, const std::string& extra_js,
        SaveCallback on_save, QueryCallback on_query = {});

    /// Stop serving the page
    void Stop();

    /// Set the colors of the pages opened from now on. Call it from
    /// SetColorScheme() of the plugin.
    ///
    /// \param scheme The PI_ColorScheme of OpenCPN
    void SetColorScheme(int scheme) { m_scheme = scheme; }

private:
    /// What a single server session serves
    struct Session {
        /// Unguessable path prefix, other applications can reach our port too
        std::string prefix;
        /// The page with its theme set
        std::string page;
        /// Description of the form
        std::string form;
        /// Additional JavaScript
        std::string extra_js;
        /// Translated texts of the page
        std::string strings;
        /// Values saved last. Android reloads the page for example when the
        /// screen rotates, it must not return to the original ones.
        std::string saved;
        /// Receiver of the edited values
        SaveCallback on_save;
        /// Answers questions of the extra JavaScript, may be empty
        QueryCallback on_query;
    };

    /// Accept connections until stopped, runs in the server thread
    ///
    /// \param listener Listening socket, closed on return
    /// \param session What to serve
    void Serve(int listener, Session session);

    /// Handle a single request
    ///
    /// \param fd Connected socket
    /// \param session What to serve
    void Handle(int fd, Session& session);

    /// Wait until a socket is readable
    ///
    /// \param fd The socket
    /// \param timeout_ms Maximum time to wait
    /// \return true if readable, false on timeout, error or when stopping
    bool WaitReadable(int fd, int timeout_ms) const;

    /// Color scheme of OpenCPN
    int m_scheme = 0;
    /// Server thread
    std::thread m_thread;
    /// Set to make the server thread finish
    std::atomic<bool> m_stop { false };
};

} // namespace webui

#endif // _OCPN_WEBUI_H_
