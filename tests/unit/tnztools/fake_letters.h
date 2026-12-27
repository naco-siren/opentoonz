#pragma once

#ifndef FAKE_LETTERS_H
#define FAKE_LETTERS_H

// Letters for the type tool's tests, the same on every machine: rectangles,
// 0.5 of the size wide and as high as the size, lower case letters half as
// high; an o has a hole. Each takes 0.6 of the size; 0.2 of it is below the
// base line.

#include "ttextoutlines.h"

#include <cwctype>

namespace nexttoonz_test {

class FakeLetters final : public TTextOutlines::Service {
  class Font final : public TTextOutlines::Font {
    int m_size;
    bool m_bold;

    static void addBox(TTextOutlines::Path &path, const TRectD &r) {
      path.moveTo(r.getP00());
      path.lineTo(r.getP10());
      path.lineTo(r.getP11());
      path.lineTo(r.getP01());
      path.lineTo(r.getP00());
    }

  public:
    Font(int size, bool bold) : m_size(size), m_bold(bold) {}

    TTextOutlines::Metrics metrics() const override {
      TTextOutlines::Metrics m;
      m.ascent           = m_size;
      m.descent          = m_size / 5;
      m.height           = m.ascent + m.descent;
      m.lineSpacing      = m.height + 2;
      m.averageCharWidth = m_size * 6 / 10;
      return m;
    }
    int advance(wchar_t) const override { return m_size * 6 / 10; }

    TTextOutlines::Path outline(wchar_t c) const override {
      TTextOutlines::Path path;
      if (c == L' ') return path;
      const double w = m_size * (m_bold ? 0.55 : 0.5);
      const double h = std::iswlower(c) ? m_size * 0.5 : m_size;
      addBox(path, TRectD(0, 0, w, h));
      if (c == L'o')
        addBox(path, TRectD(0.25 * w, 0.25 * h, 0.75 * w, 0.75 * h));
      return path;
    }
    TRasterGR8P picture(wchar_t c) const override {
      const TTextOutlines::Path path = outline(c);
      const TTextOutlines::Metrics m = metrics();
      TRasterGR8P picture(m_size / 2, m.height);
      for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < picture->getLx(); ++x)
          picture->pixels(y)[x] = TPixelGR8(
              path.contains(TPointD(x + 0.5, y + 0.5 - m.descent)) ? 0 : 255);
      return picture;
    }
  };

public:
  std::vector<std::wstring> families() const override {
    return {L"Boxes", L"Crates"};
  }
  std::vector<std::wstring> styles(const std::wstring &) const override {
    return {L"Regular", L"Bold"};
  }
  std::unique_ptr<TTextOutlines::Font> font(const std::wstring &,
                                            const std::wstring &style,
                                            int size) const override {
    return std::unique_ptr<TTextOutlines::Font>(
        new Font(size, style == L"Bold"));
  }

  static void install() {
    static FakeLetters letters;
    TTextOutlines::setService(&letters);
  }
};

}  // namespace nexttoonz_test

#endif
