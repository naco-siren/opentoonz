

#include "toonz/txshsoundtextlevel.h"
#include "tconvert.h"
#include "toonz/txshleveltypes.h"
#include "tstream.h"

//-----------------------------------------------------------------------------

DEFINE_CLASS_CODE(TXshSoundTextLevel, 54)

PERSIST_IDENTIFIER(TXshSoundTextLevel, "soundTextLevel")

//=============================================================================

TXshSoundTextLevel::TXshSoundTextLevel(std::wstring name)
    : TXshLevel(m_classCode, name), m_framesText() {}

//-----------------------------------------------------------------------------

TXshSoundTextLevel::~TXshSoundTextLevel() {}

//-----------------------------------------------------------------------------

TXshSoundTextLevel *TXshSoundTextLevel::clone() const {
  TXshSoundTextLevel *sound = new TXshSoundTextLevel(m_name);
  return sound;
}

//-----------------------------------------------------------------------------

void TXshSoundTextLevel::setFrameTextW(int frameIndex,
                                       const std::wstring &text) {
  while (frameIndex >= (int)m_framesText.size()) {
    m_framesText.push_back(L" ");
  }
  m_framesText[frameIndex] = text;
}

//-----------------------------------------------------------------------------

std::wstring TXshSoundTextLevel::getFrameTextW(int frameIndex) const {
  if (frameIndex >= (int)m_framesText.size()) return std::wstring();
  return m_framesText[frameIndex];
}

//-----------------------------------------------------------------------------

void TXshSoundTextLevel::loadData(TIStream &is) {
  is >> m_name;
  setName(m_name);
  std::string tagName;
  int type = UNKNOWN_XSHLEVEL;
  while (is.matchTag(tagName)) {
    if (tagName == "type") {
      std::string v;
      is >> v;
      if (v == "textSound") type = SND_TXT_XSHLEVEL;
      is.matchEndTag();
    } else if (tagName == "frame") {
      std::wstring text;
      is >> text;
      m_framesText.push_back(roundTripAsQString(text));  // as a QString kept it
      is.matchEndTag();
    } else
      throw TException("unexpected tag " + tagName);
  }
  setType(type);
}

//-----------------------------------------------------------------------------

void TXshSoundTextLevel::saveData(TOStream &os) {
  os << m_name;
  int i;
  for (i = 0; i < m_framesText.size(); i++) {
    os.openChild("frame");
    os << toUtf8AsQString(m_framesText[i]);  // as QString was written
    os.closeChild();
  }
  os.child("type") << L"textSound";
}
