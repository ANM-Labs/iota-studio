// Copyright (C) 2026 Vorlie
// This file is part of Iota Studio.
//
// Iota Studio is free software: you can redistribute it and/or modify
// it under the terms of the GNU General Public License as published by
// the Free Software Foundation, either version 3 of the License, or
// (at your option) any later version.
//
// Iota Studio is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
//
// See the LICENSE file for the full license text.
// SPDX-License-Identifier: GPL-3.0-or-later

#include "gl_loader.hpp"

#ifdef IOTA_RHI_GL45_USE_GLFW
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#endif

#include <string>

namespace iota::rhi::gl {

namespace {

void* resolveGlSymbol(const char* name, GlProcResolverFn resolver, void* userData) {
  void* ptr = nullptr;
  if (resolver != nullptr) {
    ptr = resolver(name, userData);
  }
#ifdef IOTA_RHI_GL45_USE_GLFW
  else {
    ptr = reinterpret_cast<void*>(glfwGetProcAddress(name));
  }
#endif
#ifdef _WIN32
  // wglGetProcAddress returns 0, 1, 2, 3, or -1 for invalid / core 1.1 symbols
  if (ptr == nullptr ||
      ptr == reinterpret_cast<void*>(0x1) ||
      ptr == reinterpret_cast<void*>(0x2) ||
      ptr == reinterpret_cast<void*>(0x3) ||
      ptr == reinterpret_cast<void*>(-1)) {
    static HMODULE openglModule = GetModuleHandleA("opengl32.dll");
    if (openglModule != nullptr) {
      ptr = reinterpret_cast<void*>(GetProcAddress(openglModule, name));
    } else {
      ptr = nullptr;
    }
  }
#endif
  return ptr;
}

template <typename FnPtr>
bool loadFn(FnPtr& dst, const char* name, GlProcResolverFn resolver, void* userData, std::string* outError) {
  void* sym = resolveGlSymbol(name, resolver, userData);
  if (!sym) {
    if (outError) {
      *outError = std::string("Missing OpenGL symbol: ") + name;
    }
    return false;
  }
  dst = reinterpret_cast<FnPtr>(sym);
  return true;
}

template <typename FnPtr>
void loadOptionalFn(FnPtr& dst, const char* name, GlProcResolverFn resolver, void* userData) {
  void* sym = resolveGlSymbol(name, resolver, userData);
  dst = reinterpret_cast<FnPtr>(sym);
}

}  // namespace

bool loadGlProcs(GlProcs& p, GlProcResolverFn resolver, void* userData, std::string* outError) {
#ifndef IOTA_RHI_GL45_USE_GLFW
  if (resolver == nullptr) {
    if (outError) {
      *outError = "No OpenGL symbol resolver provided (iota_rhi_gl45 built without GLFW)";
    }
    return false;
  }
#endif
  const bool coreOk =
      loadFn(p.CreateShader, "glCreateShader", resolver, userData, outError) &&
      loadFn(p.ShaderSource, "glShaderSource", resolver, userData, outError) &&
      loadFn(p.CompileShader, "glCompileShader", resolver, userData, outError) &&
      loadFn(p.GetShaderiv, "glGetShaderiv", resolver, userData, outError) &&
      loadFn(p.GetShaderInfoLog, "glGetShaderInfoLog", resolver, userData, outError) &&
      loadFn(p.DeleteShader, "glDeleteShader", resolver, userData, outError) &&
      loadFn(p.CreateProgram, "glCreateProgram", resolver, userData, outError) &&
      loadFn(p.AttachShader, "glAttachShader", resolver, userData, outError) &&
      loadFn(p.LinkProgram, "glLinkProgram", resolver, userData, outError) &&
      loadFn(p.GetProgramiv, "glGetProgramiv", resolver, userData, outError) &&
      loadFn(p.GetProgramInfoLog, "glGetProgramInfoLog", resolver, userData, outError) &&
      loadFn(p.UseProgram, "glUseProgram", resolver, userData, outError) &&
      loadFn(p.DeleteProgram, "glDeleteProgram", resolver, userData, outError) &&
      loadFn(p.GetUniformLocation, "glGetUniformLocation", resolver, userData, outError) &&
      loadFn(p.Uniform1i, "glUniform1i", resolver, userData, outError) &&
      loadFn(p.Uniform1f, "glUniform1f", resolver, userData, outError) &&
      loadFn(p.Uniform2f, "glUniform2f", resolver, userData, outError) &&
      loadFn(p.Uniform3f, "glUniform3f", resolver, userData, outError) &&
      loadFn(p.Uniform4f, "glUniform4f", resolver, userData, outError) &&
      loadFn(p.UniformMatrix4fv, "glUniformMatrix4fv", resolver, userData, outError) &&
      loadFn(p.GenVertexArrays, "glGenVertexArrays", resolver, userData, outError) &&
      loadFn(p.DeleteVertexArrays, "glDeleteVertexArrays", resolver, userData, outError) &&
      loadFn(p.BindVertexArray, "glBindVertexArray", resolver, userData, outError) &&
      loadFn(p.GenBuffers, "glGenBuffers", resolver, userData, outError) &&
      loadFn(p.DeleteBuffers, "glDeleteBuffers", resolver, userData, outError) &&
      loadFn(p.BindBuffer, "glBindBuffer", resolver, userData, outError) &&
      loadFn(p.BufferData, "glBufferData", resolver, userData, outError) &&
      loadFn(p.BufferSubData, "glBufferSubData", resolver, userData, outError) &&
      loadFn(p.BufferStorage, "glBufferStorage", resolver, userData, outError) &&
      loadFn(p.MapBufferRange, "glMapBufferRange", resolver, userData, outError) &&
      loadFn(p.UnmapBuffer, "glUnmapBuffer", resolver, userData, outError) &&
      loadFn(p.DrawElementsBaseVertex, "glDrawElementsBaseVertex", resolver, userData, outError) &&
      loadFn(p.VertexAttribDivisor, "glVertexAttribDivisor", resolver, userData, outError) &&
      loadFn(p.DrawElementsInstanced, "glDrawElementsInstanced", resolver, userData, outError) &&
      loadFn(p.FenceSync, "glFenceSync", resolver, userData, outError) &&
      loadFn(p.ClientWaitSync, "glClientWaitSync", resolver, userData, outError) &&
      loadFn(p.DeleteSync, "glDeleteSync", resolver, userData, outError) &&
      loadFn(p.EnableVertexAttribArray, "glEnableVertexAttribArray", resolver, userData, outError) &&
      loadFn(p.VertexAttribPointer, "glVertexAttribPointer", resolver, userData, outError) &&
      loadFn(p.ActiveTexture, "glActiveTexture", resolver, userData, outError) &&
      loadFn(p.GenerateMipmap, "glGenerateMipmap", resolver, userData, outError) &&
      loadFn(p.GenFramebuffers, "glGenFramebuffers", resolver, userData, outError) &&
      loadFn(p.DeleteFramebuffers, "glDeleteFramebuffers", resolver, userData, outError) &&
      loadFn(p.BindFramebuffer, "glBindFramebuffer", resolver, userData, outError) &&
      loadFn(p.FramebufferTexture2D, "glFramebufferTexture2D", resolver, userData, outError) &&
      loadFn(p.CheckFramebufferStatus, "glCheckFramebufferStatus", resolver, userData, outError) &&
      loadFn(p.BlendFuncSeparate, "glBlendFuncSeparate", resolver, userData, outError) &&
      loadFn(p.BlendEquation, "glBlendEquation", resolver, userData, outError);

  if (coreOk) {
    loadOptionalFn(p.DrawElementsInstancedBaseInstance, "glDrawElementsInstancedBaseInstance", resolver, userData);
    loadOptionalFn(p.GenQueries, "glGenQueries", resolver, userData);
    loadOptionalFn(p.DeleteQueries, "glDeleteQueries", resolver, userData);
    loadOptionalFn(p.BeginQuery, "glBeginQuery", resolver, userData);
    loadOptionalFn(p.EndQuery, "glEndQuery", resolver, userData);
    loadOptionalFn(p.GetQueryObjectiv, "glGetQueryObjectiv", resolver, userData);
    loadOptionalFn(p.GetQueryObjectui64v, "glGetQueryObjectui64v", resolver, userData);
  }
  return coreOk;
}

}  // namespace iota::rhi::gl
