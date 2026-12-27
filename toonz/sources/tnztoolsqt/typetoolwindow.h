#pragma once

#ifndef TYPETOOLWINDOW_H
#define TYPETOOLWINDOW_H

#include <memory>

class TypeTool;
class TypeToolWindow;

//! The Qt program's, for TToolServices::makeTypeToolWindow().
std::unique_ptr<TypeToolWindow> newTypeToolWindow(TypeTool &tool);

#endif
