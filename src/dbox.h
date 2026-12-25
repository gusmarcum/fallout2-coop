#ifndef DBOX_H
#define DBOX_H

#include "color.h"
#include "window_manager.h"

namespace fallout {

enum class DialogBoxOptions : unsigned int {
    None = 0x00,
    Large = 0x01, // sfall calls this NORMAL
    Medium = 0x02, // sfall: SMALL
    NoHorizontalCentering = 0x04, // sfall: ALIGN_LEFT
    NoVerticalCentering = 0x08, // sfall: ALIGN_TOP
    YesNoButtons = 0x10,
    NoButtons = 0x20, // sfall: CLEAN
};

constexpr inline DialogBoxOptions operator&(DialogBoxOptions lhs, DialogBoxOptions rhs)
{
    return static_cast<DialogBoxOptions>(static_cast<unsigned int>(lhs) & static_cast<unsigned int>(rhs));
}

constexpr inline DialogBoxOptions operator|(DialogBoxOptions lhs, DialogBoxOptions rhs)
{
    return static_cast<DialogBoxOptions>(static_cast<unsigned int>(lhs) | static_cast<unsigned int>(rhs));
}

// TEMP DIAGNOSTIC [wmenc]: arm a one-shot trace on the NEXT showDialogBox, which
// prints every input code that box receives and which one closed it. The hunt it
// exists for is "the encounter prompt never appears, yet the server gets a decline
// within two pump spins" — a box that returns 0 that fast was answered by an input
// nobody typed, and the code alone names the source: 501 is the NO button (a mouse
// release inside its rect), KEY_ESCAPE (27) is a keystroke or an injected one from
// the viewer's own service ticker. Cleared by the box that consumes it, so an armed
// trace can never leak into an unrelated dialog. Remove with the rest of [wmenc].
void dialogBoxTraceNext(const char* tag);

// TEMP DIAGNOSTIC [wmenc]: non-null while a traced box is OPEN. The tracer above
// proved the closing input is a real KEY_ESCAPE arriving ~1 frame after the box opens
// — so the queue flush at open is not the answer and the ESC has a live producer.
// This lets every producer (the two in _process_bk, and each injection site in
// client_net.cc) name itself, but only inside the window where it matters.
const char* dialogBoxTraceActiveTag();

constexpr inline DialogBoxOptions operator~(DialogBoxOptions rhs)
{
    return static_cast<DialogBoxOptions>(~static_cast<unsigned int>(rhs));
}

struct TextInputOptions {
    int doneKeyCode = -1;
    int cancelKeyCode = -1;
    int cancelReturnCode = 0; // 0 for dbox.cc, -1 for loadsave.cc
    bool playReturnSound = true; // true for dbox.cc, false for loadsave.cc
    bool clearOnFirstBackspace = false; // false for dbox.cc, true for loadsave.cc
};

int showDialogBox(const char* title, const char** body, int bodyLength, int x, int y, ColorWithFlags titleColor, const char* secondaryButtonText, ColorWithFlags bodyColor, DialogBoxOptions flags);

inline int showDialogBox(const char* title, const char** body, int bodyLength, int x, int y, Color titleColor, const char* secondaryButtonText, Color bodyColor, DialogBoxOptions flags)
{
    return showDialogBox(title, body, bodyLength, x, y, titleColor | DRAW_TEXT_FLAG_NONE, secondaryButtonText, bodyColor | DRAW_TEXT_FLAG_NONE, flags);
}

const char* showInputDialog(const char* currentInput, int x, int y, const char* doneText, WindowFlags flags);
const char* showInputDialog(const char* currentInput, int x, int y, const char* doneText);

const char* showDescriptionInputDialog(const char* title, const char* currentInput, int maxLength,
    int windowX, int windowY, const char* doneText, const char* cancelText, WindowFlags flags);
const char* showDescriptionInputDialog(const char* title, const char* currentInput, int maxLength,
    int windowX, int windowY, const char* doneText, const char* cancelText);

int showLoadFileDialog(char* title, char** fileList, char* dest, int fileListLength, int x, int y);
int showSaveFileDialog(char* title, char** fileList, char* dest, int fileListLength, int x, int y);

} // namespace fallout

#endif /* DBOX_H */
