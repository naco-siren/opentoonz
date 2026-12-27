#pragma once

#ifndef TTEXTOUTLINES_APPLE_H
#define TTEXTOUTLINES_APPLE_H

// The shapes of letters (ttextoutlines.h) of the programs without Qt on macOS
// and iPadOS: Core Text and Core Graphics. The outlines are the fonts' own,
// the same as Qt's; the pictures of the letters are smoothed by Core Graphics.
// Texts with a format of their own (Markdown) are not laid out.

namespace TTextOutlines {
class Service;
}

//! For TTextOutlines::setService().
TTextOutlines::Service *textOutlinesOfApple();

#endif
