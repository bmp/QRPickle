#pragma once
#include <lvgl.h>
#include <stdint.h>

// Every dialog on the device in one style (theme colours, a black dimming overlay in every theme, 290 px
// wide): the sleep question, the Cloud OTA confirmation, the board notices, the factory reset countdown.
// Open dialogs (and other full-screen objects on the top layer, track()) are remembered so a page that must
// be on top, touch calibration, can close them first (review 2026-12-03).
namespace ui {
    namespace msg_box {
        enum class Button : uint8_t { Neutral,
                                      Primary,  // the accent colour: the suggested choice
                                      Alert };  // red: a choice that turns something off
        // A modal dialog on the top layer; title or text may be null.
        lv_obj_t* open(const char* title, const char* text);
        // A footer button; its callback gets `data`, or the dialog when data is null (see close_cb).
        lv_obj_t* button(lv_obj_t* box, const char* text, Button kind, lv_event_cb_t cb, void* data = nullptr);
        // A dialog button's colours on any button (a dialog laid out by hand: the power table's column heads).
        void style_button(lv_obj_t* b, Button kind);
        // A button callback that closes the dialog it belongs to.
        void close_cb(lv_event_t* e);
        // Closes the dialog after ms (a board without touch can't tap a button); closing it sooner cancels.
        void close_after(lv_obj_t* box, uint32_t ms);
        // Remembers another full-screen object on the top layer (a QR code page), removed by close_all().
        void track(lv_obj_t* top);
        // Closes every open dialog and tracked object.
        void close_all();
        // A dialog only its own buttons may close (the board choice saves the board): the home button leaves it.
        void must_answer(lv_obj_t* box);
        bool answer_pending();
    }  // namespace msg_box
}  // namespace ui
