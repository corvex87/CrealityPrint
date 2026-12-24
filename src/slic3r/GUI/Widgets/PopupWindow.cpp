#include "PopupWindow.hpp"

#ifdef __WXGTK__
#include <gtk/gtk.h>
#include "slic3r/GUI/LinuxDisplayBackend.hpp"
#endif

static wxWindow *GetTopParent(wxWindow *pWindow)
{
    wxWindow *pWin = pWindow;
    while (pWin->GetParent()) {
        pWin = pWin->GetParent();
        if (auto top = dynamic_cast<wxNonOwnedWindow*>(pWin))
            return top;
    }
    return pWin;
}

bool PopupWindow::Create(wxWindow *parent, int style)
{
    if (!wxPopupTransientWindow::Create(parent, style))
        return false;
#if defined(__WXGTK__) || defined(__WXOSX__)
    GetTopParent(parent)->Bind(wxEVT_ACTIVATE, &PopupWindow::topWindowActiavate, this);
#endif
    return true;
}

PopupWindow::~PopupWindow()
{
#if defined(__WXGTK__) || defined(__WXOSX__)
    GetTopParent(this)->Unbind(wxEVT_ACTIVATE, &PopupWindow::topWindowActiavate, this);
#endif
}

#ifdef __WXGTK__
template<class Fn> static void for_each_tooltip_window(Fn fn)
{
    GList *toplevels = gtk_window_list_toplevels();
    for (GList *l = toplevels; l; l = l->next)
        if (gtk_window_get_type_hint(GTK_WINDOW(l->data)) == GDK_WINDOW_TYPE_HINT_TOOLTIP)
            fn(GTK_WINDOW(l->data));
    g_list_free(toplevels);
}

void PopupWindow::Popup(wxWindow *focus)
{
    // Popup() pushes event handlers each time; pushing them twice links them to themselves.
    if (IsShown())
        return;
    // Only Dismiss() removes the handlers, a plain Hide() leaves them in place.
    if (m_child != nullptr || m_focus != nullptr)
        PopHandlers();
    wxPopupTransientWindow::Popup(focus);
}

bool PopupWindow::Show(bool show)
{
    // On Wayland a visible tooltip is itself an xdg_popup and GDK maps a new popup only as a child of the
    // topmost one. GTK hides the tooltip only after the click was handled, so hide it before mapping.
    if (show && !IsShown() && Slic3r::GUI::is_running_on_wayland())
        for_each_tooltip_window([](GtkWindow *win) { gtk_widget_hide(GTK_WIDGET(win)); });
    return wxPopupTransientWindow::Show(show);
}

// Whether a tooltip of a widget in this popup, or in a popup opened from it, is on screen.
static bool own_tooltip_mapped(GtkWindow *popup)
{
    bool mapped = false;
    for_each_tooltip_window([popup, &mapped](GtkWindow *win) {
        // The compositor can dismiss a tooltip without GTK hiding the widget, so ask GDK.
        GdkWindow *gdk_win = gtk_widget_get_window(GTK_WIDGET(win));
        if (!gdk_win || !gdk_window_is_visible(gdk_win))
            return;
        for (GtkWindow *w = gtk_window_get_transient_for(win); w && !mapped; w = gtk_window_get_transient_for(w))
            mapped = w == popup;
    });
    return mapped;
}
#endif

#if defined(__WXGTK__) || defined(__WXOSX__)
void PopupWindow::topWindowActiavate(wxActivateEvent &event)
{
    event.Skip();
#ifdef __WXGTK__
    // On Wayland a tooltip of the popup takes the keyboard focus from the toplevel; the user is still on the popup.
    if (!event.GetActive() && IsShown() && Slic3r::GUI::is_running_on_wayland() && own_tooltip_mapped(GTK_WINDOW(m_widget)))
        return;
#endif
    if (!event.GetActive() && IsShown() && ShouldDismissOnTopWindowDeactivate())
        DismissAndNotify();
}
#endif
