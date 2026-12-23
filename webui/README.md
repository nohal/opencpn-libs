# webui

Touch friendly pages for plugins on Android, where the wxQt dialogs are hard to use.
Made for settings, but a page may also be any other part of the user interface, for
example a search. The plugin describes the page as JSON, the library serves it on the
loopback interface and opens it in the web view of OpenCPN. The plugin gets the edited
values back as JSON and may answer questions while the page is open.

Works on Android. Builds also on Linux, where the page opens in the default
browser, for tests and development.

## Using it

In CMake, for Android after the inclusion of `AndroidLibs`:

    add_subdirectory("${CMAKE_SOURCE_DIR}/opencpn-libs/webui")
    target_link_libraries(${PACKAGE_NAME} ocpn::webui)

In the plugin, with `webui::Page m_page;` as a member:

    void my_pi::ShowPreferencesDialog(wxWindow* parent)
    {
    #ifdef __ANDROID__
        if (m_page.Open(FormJson(), "", [this](const std::string& values) {
                Apply(values); // Edited values, always validate them
                SaveConfig();
            })) {
            return;
        }
    #endif
        // The usual dialog, also the fallback if the page can't be shown
    }

- `Open()` returns immediately. The callback runs later in the main thread, once
  for each save.
- Call `Stop()` and `DeletePendingEvents()` in `DeInit()` before deleting
  anything the callback uses.
- Pass the color scheme on in `SetColorScheme()` of the plugin with
  `m_page.SetColorScheme(cs)`. The page is then light by day, dark at dusk and dim
  without blue at night. The dark mode of Android is not used.
- All texts are UTF-8. Use any JSON library.
- To get the texts of the page translated, add
  `opencpn-libs/webui/webui.cpp` to `po/POTFILES.in`.

The _Close_ button returns to OpenCPN, _Save and close_ if there are changes. The
page saves also when the user leaves it another way, as the Back button of Android
closes it from any screen. Unwanted changes are reverted with the _Discard_ button.

## The form

    {
      "title": "My plugin",
      "values": { "opacity": 50, "color": "#FF0000", "commands": [] },
      "fields": [
        { "key": "opacity", "label": "Opacity", "type": "number", "min": 0, "max": 100 },
        { "key": "color", "label": "Color", "type": "color" },
        { "key": "commands", "label": "Commands", "type": "list",
          "title": "name", "add": "Add command", "defaults": { "name": "New", "cmd": "" },
          "fields": [
            { "key": "name", "label": "Name", "type": "text" },
            { "key": "cmd", "label": "Command", "type": "text" } ] }
      ]
    }

`values` come back edited and otherwise unchanged, including keys without a field.
A value stored as a string stays a string.

| Type     | Value                         | Options                                         |
| -------- | ----------------------------- | ----------------------------------------------- |
| `bool`   | true, false                   |                                                 |
| `text`   | string                        |                                                 |
| `number` | number                        | `min`, `max`, `step` (whole numbers by default) |
| `choice` | index of the option           | `options`: strings, or `{ "value", "label" }`   |
| `color`  | `#RRGGBB`                     |                                                 |
| `info`   | shown as text, can't be edited |                                                |
| `list`   | array of objects              | see below                                       |

Options of a `list`:

- `title`: key of the value used as the name of an item
- `fields`: fields of an item, may contain further lists
- `add`: label of the button adding an item. Without it items can't be added or
  deleted.
- `defaults`: values of a new item
- `reorder`: true to allow changing the order
- `variant`, `variants`: for lists with items of several types. `variant` is the key
  of the value holding the type, `variants` maps the types to
  `{ "label", "fields", "defaults" }`.

A field without a `label` uses the whole width.

Optional parts of the form:

- `autosave`: true to save changes when the page is closed without offering _Save_ and
  _Discard_, for pages which are not about settings
- `open`: indexes of the items to open, for example `[0, 2]` for the third item of the
  list in the first item of the first list
- `data`: anything the extra JavaScript needs

## Own controls

`extra_js`, the second parameter of `Open()`, may add field types and nothing else:

    webui.types.shout = (field, item, change) =>
      webui.el('input', { value: item[field.key],
        onchange: (e) => change(e.target.value.toUpperCase()) });

- `types.<name>(field, item, change)` returns an element or an array of them.
  `change(value)` stores the new value.
- `fieldsFor(fields, item, list)`, if set, returns the fields to show for a list item.
- `data`: `data` of the form
- Use the colors of the page, for example `var(--text)`, `--dim`, `--card`, `--line`,
  `--accent` and `--danger`, they follow the color scheme.
- `el(tag, properties, ...children)` creates an element. Texts are never interpreted as
  HTML, do not use `innerHTML`: names often come from the network.
- `dialog(title, content, [[label, class, function], ...])` shows a dialog.
- `refresh()` draws the screen again.
- `query(question)` asks the plugin while the page is open. Returns a promise of the
  answer of `on_query`, the fourth parameter of `Open()`. It gets the question and
  returns the answer as JSON text. It runs in the server thread, so it must not touch
  the GUI and whatever it shares with the main thread has to be protected.
- `close()` saves and returns to OpenCPN.
- `t(text)` translates a text of the page.

`alert()`, `confirm()` and file inputs do not work in the web view of OpenCPN.

## Security

Other applications on the device can connect to the port, so the address contains a
random token and requests without it are refused. The page is served until the plugin
stops it or opens another one.
