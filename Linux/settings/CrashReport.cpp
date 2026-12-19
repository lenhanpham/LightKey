// lightkey-settings --crash-report [--dialog]: after the engine crashed (Linux/ibus/Crash.cpp wrote the report, IBus
// started the engine again). Like the Mac's CrashReporter.swift: one question for the newest report from the last 3
// days, every pending report marked handled either way; "always" (CrashReportsAuto) sends without asking.
// The engine starts lightkey-helper for this (Helper.cpp: the same steps without GTK); it comes here for the dialog
// (--dialog) when there is no notification server with actions, and so does a lightkey-settings without the helper.
// The question is a desktop notification (the engine has no window; notify-send is already used for the update
// notice), with an Adwaita dialog when the notification can't be shown, or with --dialog. Upload and notification:
// Background.cpp.
#include "Common.h"
#include "Background.h"
#include "../ibus/Crash.h"
#include <cstring>
#include <ctime>
using namespace lightkey;

static std::string _report; static bool _sendChosen = false;
// A dialog without a parent window doesn't emit "closed" (libadwaita 1.5): the answer ends the process. The upload
// (blocking) waits until the dialog has gone from the screen.
static void onDialogResponse(AdwAlertDialog*, const char* r, gpointer check) {
    _sendChosen = !strcmp(r, "send");
    if (_sendChosen && gtk_check_button_get_active(GTK_CHECK_BUTTON(check))) prefs::setInt("CrashReportsAuto", 1);
    g_timeout_add(400, [](gpointer app) -> gboolean {
        if (_sendChosen) bg::sendReport(_report);
        g_application_release(G_APPLICATION(app)); g_application_quit(G_APPLICATION(app)); return G_SOURCE_REMOVE; }, g_application_get_default());
}
static void askWithDialog(GtkApplication* app) {
    AdwDialog* d = adw_alert_dialog_new(bg::kCrashTitle, bg::kCrashBody);
    adw_alert_dialog_add_responses(ADW_ALERT_DIALOG(d), "no", "Không gửi", "send", "Gửi báo cáo", nullptr);
    adw_alert_dialog_set_response_appearance(ADW_ALERT_DIALOG(d), "send", ADW_RESPONSE_SUGGESTED);
    adw_alert_dialog_set_default_response(ADW_ALERT_DIALOG(d), "send"); adw_alert_dialog_set_close_response(ADW_ALERT_DIALOG(d), "no");
    GtkWidget* check = gtk_check_button_new_with_label("Luôn gửi, không hỏi lại"); gtk_widget_set_halign(check, GTK_ALIGN_CENTER);
    adw_alert_dialog_set_extra_child(ADW_ALERT_DIALOG(d), check);
    g_signal_connect(d, "response", G_CALLBACK(onDialogResponse), check);
    g_application_hold(G_APPLICATION(app));
    adw_dialog_present(d, nullptr);
}

void crashReport(GtkApplication* app, bool dialog, const std::string& reportName) {
    if (!reportName.empty()) {
        // already selected and marked handled by lightkey-helper (or main()'s pre-GTK notification fallback)
        _report = bg::resolveReport(reportName);
        if (_report.empty()) return;
        askWithDialog(app);
        return;
    }
    std::vector<std::string> files = crash::pending();
    if (files.empty()) return;
    _report = files.front();
    prefs::setInt("CrashReportsSeenUntil", (int)time(nullptr));   // handled, whatever the answer
    if (prefs::getInt("CrashReportsAuto", 0)) { bg::sendReport(_report); return; }
    if (dialog || !bg::askWithNotification(_report)) askWithDialog(app);
}
