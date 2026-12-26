#pragma once

#ifndef TOOLEVENTS_H
#define TOOLEVENTS_H

// What the shell tells a tool: the pointer, a key. Step 6 of
// doc/nexttoonz_phase3_canvas.md: nothing of Qt here. The Qt application
// makes them of Qt's events in sceneviewerevents.cpp, and only there; the
// native shells will make them of theirs.

// TnzCore includes
#include "tcommon.h"
#include "tgeometry.h"

// STD includes
#include <string>

#undef DVAPI
#undef DVVAR
#ifdef TNZTOOLS_EXPORTS
#define DVAPI DV_EXPORT_API
#define DVVAR DV_EXPORT_VAR
#else
#define DVAPI DV_IMPORT_API
#define DVVAR DV_IMPORT_VAR
#endif

//*****************************************************************************************
//    TMouseEvent  definition
//*****************************************************************************************

class DVAPI TMouseEvent {
public:
  enum ModifierBitshift  //! \brief  Bit shifts from 1 associated with modifier
                         //! keys.
  {
    SHIFT_BITSHIFT,  //!< Bit shift for the Shift key modifier.
    ALT_BITSHIFT,    //!< Bit shift for the Alt key modifier.
    CTRL_BITSHIFT    //!< Bit shift for the Ctrl key modifier.
  };

  enum ModifierMask  //! \brief  Bitmask specifying modifier keys applying on a
  {                  //!         mouse event.
    NO_KEY    = 0x0,
    SHIFT_KEY = (1 << SHIFT_BITSHIFT),  //!< Shift key is being pressed.
    ALT_KEY   = (1 << ALT_BITSHIFT),    //!< Alt key is begin pressed.
    CTRL_KEY  = (1 << CTRL_BITSHIFT)    //!< Ctrl key is being pressed.
  };

  //! A button; other values are the further buttons of a mouse, a bit each.
  //! The values are Qt's.
  enum Button : int {
    NoButton     = 0,
    LeftButton   = 1,
    RightButton  = 2,
    MiddleButton = 4
  };
  typedef int Buttons;  //!< Several, or-ed.

public:
  TPointD m_pos;  //!< Mouse position in window coordinates, bottom-left origin.
  double m_pressure;  //!< Pressure of the tablet pen (0.0 - 1.0) , or 1.0 for
                      //! pure mouse events.

  ModifierMask m_modifiersMask;  //!< Bitmask specifying key modifiers applying
                                 //! on the event.

  Buttons m_buttons;   //!< The buttons that are down.
  Button m_button;     //!< The one that caused the event.
  TPointD m_mousePos;  //!< Mouse position in the widget's own coordinates:
                       //!  logical pixels, top-left origin.
  bool m_isTablet;
  bool m_isHighFrequent;

public:
  TMouseEvent()
      : m_pressure(1.0)
      , m_modifiersMask(NO_KEY)
      , m_buttons(NoButton)
      , m_button(NoButton)
      , m_isTablet(false)
      , m_isHighFrequent(false) {}

  bool isShiftPressed() const { return (m_modifiersMask & SHIFT_KEY); }
  bool isAltPressed() const { return (m_modifiersMask & ALT_KEY); }
  bool isCtrlPressed() const { return (m_modifiersMask & CTRL_KEY); }

  bool isLeftButtonPressed() const { return (m_buttons & LeftButton) != 0; }
  Buttons buttons() const { return m_buttons; }
  Button button() const { return m_button; }
  TPointD mousePos() const { return m_mousePos; }
  bool isTablet() const { return m_isTablet; }
  bool isHighFrequent() const { return m_isHighFrequent; }

  void setModifiers(bool shiftPressed, bool altPressed, bool ctrlPressed) {
    m_modifiersMask = ModifierMask((shiftPressed << SHIFT_BITSHIFT) |
                                   (altPressed << ALT_BITSHIFT) |
                                   (ctrlPressed << CTRL_BITSHIFT));
  }

  ModifierMask getModifiersMask() const { return m_modifiersMask; }
};

//*****************************************************************************************
//    TKeyEvent  definition
//*****************************************************************************************

//! A key pressed.
class DVAPI TKeyEvent {
public:
  //! The keys the tools know. The others have their own number: a printable
  //! key its character (the capital letter), and what the numbers are is what
  //! they are in Qt.
  enum Key : int {
    Key_None      = 0,
    Key_0         = '0',
    Key_9         = '9',
    Key_A         = 'A',
    Key_Escape    = 0x01000000,
    Key_Backspace = 0x01000003,
    Key_Return    = 0x01000004,
    Key_Enter     = 0x01000005,  //!< The keypad's.
    Key_Insert    = 0x01000006,
    Key_Delete    = 0x01000007,
    Key_Home      = 0x01000010,
    Key_End       = 0x01000011,
    Key_Left      = 0x01000012,
    Key_Up        = 0x01000013,
    Key_Right     = 0x01000014,
    Key_Down      = 0x01000015,
    Key_PageUp    = 0x01000016,
    Key_PageDown  = 0x01000017,
    Key_Shift     = 0x01000020,
    Key_Control   = 0x01000021,  //!< Command on a Mac, like CtrlModifier.
    Key_Meta      = 0x01000022,
    Key_Alt       = 0x01000023,
    Key_CapsLock  = 0x01000024,
    Key_F1        = 0x01000030,
    Key_F3        = 0x01000032,
    Key_AltGr     = 0x01001103
  };

  enum Modifier : int {
    NoModifier     = 0x0,
    ShiftModifier  = 0x1,
    AltModifier    = 0x2,
    CtrlModifier   = 0x4,  //!< Command on a Mac.
    MetaModifier   = 0x8,  //!< Control on a Mac.
    KeypadModifier = 0x10,
    OtherModifier  = 0x20
  };

  int m_key       = Key_None;
  int m_modifiers = NoModifier;  //!< Or-ed.

  //! What the key types; for the platform's paste shortcut, the text of the
  //! clipboard (lines end with \r, as the Return key types).
  std::wstring m_text;
  bool m_isPaste = false;

public:
  int key() const { return m_key; }
  const std::wstring &text() const { return m_text; }
  bool isPaste() const { return m_isPaste; }

  // (questions instead of the bits, which are not those of Qt)
  bool hasModifiers() const { return m_modifiers != NoModifier; }
  bool isShiftPressed() const { return (m_modifiers & ShiftModifier) != 0; }
  bool isCtrlPressed() const { return (m_modifiers & CtrlModifier) != 0; }
  bool isArrow() const {
    return m_key == Key_Up || m_key == Key_Down || m_key == Key_Left ||
           m_key == Key_Right;
  }
};

#endif
