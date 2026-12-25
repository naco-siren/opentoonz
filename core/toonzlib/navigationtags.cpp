#include "toonz/navigationtags.h"

#include "tconvert.h"
#include "tstream.h"
#include "texception.h"
#include "tenv.h"

#ifndef _WIN32
#include <limits.h>
#endif

namespace {
// What QColor(r, g, b) held: a component out of 0..255 made it invalid, and
// an invalid colour gave 0, 0, 0 (opaque).
TPixel32 color(int r, int g, int b) {
  if (r < 0 || r > 255 || g < 0 || g > 255 || b < 0 || b > 255)
    return TPixel32(0, 0, 0, 255);
  return TPixel32(r, g, b, 255);
}
}  // namespace

TEnv::IntVar NavigationTagLastColorR("NavigationTagLastColorR", 255);
TEnv::IntVar NavigationTagLastColorG("NavigationTagLastColorG", 0);
TEnv::IntVar NavigationTagLastColorB("NavigationTagLastColorB", 255);

NavigationTags::NavigationTags() {
  m_lastTagColorUsed = color(NavigationTagLastColorR, NavigationTagLastColorG,
                             NavigationTagLastColorB);
}

//-----------------------------------------------------------------------------

int NavigationTags::getCount() const {
  if (m_tags.empty()) return 0;
  return m_tags.size();
}

//-----------------------------------------------------------------------------

NavigationTags::Tag NavigationTags::getTag(int frame) {
  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame == frame) return m_tags[i];

  return Tag();
}

//-----------------------------------------------------------------------------

void NavigationTags::addTag(int frame, const std::wstring &label) {
  if (frame < 0 || isTagged(frame)) return;

  m_tags.push_back(Tag(frame, label, m_lastTagColorUsed));

  std::sort(m_tags.begin(), m_tags.end());
}

//-----------------------------------------------------------------------------

void NavigationTags::removeTag(int frame) {
  if (frame < 0) return;

  Tag tag = getTag(frame);
  if (tag.m_frame == -1) return;

  std::vector<Tag>::iterator it;
  for (it = m_tags.begin(); it != m_tags.end(); it++)
    if (it->m_frame == frame) {
      m_tags.erase(it);
      break;
    }
}

//-----------------------------------------------------------------------------

void NavigationTags::clearTags() { m_tags.clear(); }

//-----------------------------------------------------------------------------

bool NavigationTags::isTagged(int frame) {
  if (frame < 0) return false;

  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame == frame) return true;

  return false;
}

//-----------------------------------------------------------------------------

void NavigationTags::moveTag(int fromFrame, int toFrame) {
  if (fromFrame < 0 || toFrame < 0 || isTagged(toFrame)) return;

  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame == fromFrame) {
      m_tags[i].m_frame = toFrame;
      std::sort(m_tags.begin(), m_tags.end());
      break;
    }
}

//-----------------------------------------------------------------------------

// WARNING: When shifting left, shiftTag callers MUST take care of shifting tags
// to frame < 0 or handle possible frame collisions.  This will not do it
// for you!
void NavigationTags::shiftTags(int startFrame, int shift) {
  if (!m_tags.size()) return;

  for (int i = 0; i < m_tags.size(); i++) {
    if (m_tags[i].m_frame < startFrame) continue;
    m_tags[i].m_frame += shift;
  }
}

//-----------------------------------------------------------------------------

int NavigationTags::getPrevTag(int currentFrame) {
  if (currentFrame < 0) return -1;

  int index        = -1;
  int closestFrame = -1;
  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame < currentFrame && m_tags[i].m_frame > closestFrame) {
      index        = i;
      closestFrame = m_tags[i].m_frame;
    }

  return index >= 0 ? m_tags[index].m_frame : -1;
}

//-----------------------------------------------------------------------------

int NavigationTags::getNextTag(int currentFrame) {
  int index        = -1;
  int closestFrame = INT_MAX;
  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame > currentFrame && m_tags[i].m_frame < closestFrame) {
      index        = i;
      closestFrame = m_tags[i].m_frame;
    }

  return index >= 0 ? m_tags[index].m_frame : -1;
}

//-----------------------------------------------------------------------------

std::wstring NavigationTags::getTagLabel(int frame) {
  Tag tag = getTag(frame);

  return tag.m_label;
}

//-----------------------------------------------------------------------------

void NavigationTags::setTagLabel(int frame, const std::wstring &label) {
  if (frame < 0) return;

  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame == frame) {
      m_tags[i].m_label = label;
      break;
    }
}

//-----------------------------------------------------------------------------

TPixel32 NavigationTags::getTagColor(int frame) {
  Tag tag = getTag(frame);

  return (tag.m_frame == -1) ? m_lastTagColorUsed : tag.m_color;
}

//-----------------------------------------------------------------------------

void NavigationTags::setTagColor(int frame, TPixel32 color) {
  color.m = 255;
  if (frame < 0) return;

  for (int i = 0; i < m_tags.size(); i++)
    if (m_tags[i].m_frame == frame) {
      m_tags[i].m_color = color;
      break;
    }

  m_lastTagColorUsed      = color;
  NavigationTagLastColorR = color.r;
  NavigationTagLastColorG = color.g;
  NavigationTagLastColorB = color.b;
}

//-----------------------------------------------------------------------------

void NavigationTags::saveData(TOStream &os) {
  int i;
  os.openChild("Tags");
  for (i = 0; i < getCount(); i++) {
    os.openChild("tag");
    Tag tag = m_tags.at(i);
    os << tag.m_frame;
    os << toUtf8AsQString(tag.m_label);  // as the QString was written
    os << (int)tag.m_color.r;
    os << (int)tag.m_color.g;
    os << (int)tag.m_color.b;
    os.closeChild();
  }
  os.closeChild();
}

//-----------------------------------------------------------------------------

void NavigationTags::loadData(TIStream &is) {
  while (!is.eos()) {
    std::string tagName;
    if (is.matchTag(tagName)) {
      if (tagName == "Tags") {
        while (!is.eos()) {
          std::string tagName;
          if (is.matchTag(tagName)) {
            if (tagName == "tag") {
              Tag tag;
              is >> tag.m_frame;
              std::wstring text;
              is >> text;
              tag.m_label = roundTripAsQString(text);  // as it went through QString
              int r, g, b;
              is >> r;
              is >> g;
              is >> b;
              tag.m_color = color(r, g, b);
              m_tags.push_back(tag);
            }
          } else
            throw TException("expected <tag>");
          is.closeChild();
        }
      } else
        throw TException("expected <Tags>");
      is.closeChild();
    } else
      throw TException("expected tag");
  }
}
