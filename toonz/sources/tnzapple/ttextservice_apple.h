#pragma once

#ifndef TTEXTSERVICE_APPLE_H
#define TTEXTSERVICE_APPLE_H

// The text service (ttextservice.h) of the programs without Qt on macOS and
// iPadOS: Core Text and Core Graphics, no AppKit and no UIKit (question Q2 of
// doc/nexttoonz_phase3_canvas.md).
//
// It answers the same calls as the desktop's Qt one, with the platform's own
// fonts and rasteriser: the pixels are not Qt's.

namespace TTextService {
class Service;
}

//! For TTextService::setService().
TTextService::Service *textServiceOfApple();

#endif
