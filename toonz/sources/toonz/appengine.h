#pragma once

#ifndef APPENGINE_H
#define APPENGINE_H

namespace nt {
class Engine;
}

//! The engine (nexttoonzengine) over the core as main() has set it up, made
//! when it is first asked for, on the main thread; it lives as long as the
//! application (step 20.1c of doc/nexttoonz_core_noqt.md). Throws a
//! TException when it cannot be made.
nt::Engine *appEngine();

#endif
