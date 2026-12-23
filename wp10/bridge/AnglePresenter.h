#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <windows.h>
#include <wrl/client.h>
#include <windows.ui.xaml.media.dxinterop.h>
#include "frontend/glad/glad.h"
#include "Platform.h"

// Lightweight ANGLE (EGL / OpenGL ES 3.x on D3D11) presenter for Windows 10 Mobile.
// Loads libEGL.dll and libGLESv2.dll from the app package at runtime using
// LoadPackagedLibrary so no external ANGLE headers or import libraries are needed.
class AnglePresenter
{
public:
    static constexpr int Width = 256;
    static constexpr int Height = 384;
    static constexpr int ScreenHeight = 192;

    using EGLDisplay = void*;
    using EGLConfig = void*;
    using EGLContext = void*;
    using EGLSurface = void*;
    using EGLNativeDisplayType = void*;
    using EGLNativeWindowType = IUnknown*;
    using EGLint = int32_t;
    using EGLenum = uint32_t;
    using EGLBoolean = uint32_t;

    static constexpr EGLDisplay EGL_NO_DISPLAY_V = nullptr;
    static constexpr EGLContext EGL_NO_CONTEXT_V = nullptr;
    static constexpr EGLSurface EGL_NO_SURFACE_V = nullptr;
    static constexpr EGLint EGL_NONE_V = 0x3038;
    static constexpr EGLint EGL_RED_SIZE_V = 0x3024;
    static constexpr EGLint EGL_GREEN_SIZE_V = 0x3023;
    static constexpr EGLint EGL_BLUE_SIZE_V = 0x3022;
    static constexpr EGLint EGL_ALPHA_SIZE_V = 0x3021;
    static constexpr EGLint EGL_DEPTH_SIZE_V = 0x3025;
    static constexpr EGLint EGL_STENCIL_SIZE_V = 0x3026;
    static constexpr EGLint EGL_SURFACE_TYPE_V = 0x3033;
    static constexpr EGLint EGL_WINDOW_BIT_V = 0x0004;
    static constexpr EGLint EGL_RENDERABLE_TYPE_V = 0x3040;
    static constexpr EGLint EGL_OPENGL_ES3_BIT_V = 0x0040;
    static constexpr EGLint EGL_CONTEXT_CLIENT_VERSION_V = 0x3098;
    static constexpr EGLint EGL_CONTEXT_MAJOR_VERSION_V = 0x3098;
    static constexpr EGLint EGL_CONTEXT_MINOR_VERSION_V = 0x30FB;
    static constexpr EGLenum EGL_OPENGL_ES_API_V = 0x30A0;
    static constexpr EGLint EGL_WIDTH_V = 0x3057;
    static constexpr EGLint EGL_HEIGHT_V = 0x3056;
    static constexpr EGLint EGL_PLATFORM_ANGLE_ANGLE_V = 0x3202;
    static constexpr EGLint EGL_PLATFORM_ANGLE_TYPE_ANGLE_V = 0x3203;
    static constexpr EGLint EGL_PLATFORM_ANGLE_TYPE_D3D11_ANGLE_V = 0x3208;
    static constexpr EGLint EGL_SWAP_INTERVAL_V = 0;

    bool Init(IUnknown* swapChainPanelUnknown)
    {
        Shutdown();
        if (!swapChainPanelUnknown)
            return false;

        m_eglLib = LoadPackagedLibrary(L"libEGL.dll", 0);
        m_glesLib = LoadPackagedLibrary(L"libGLESv2.dll", 0);
        if (!m_eglLib || !m_glesLib)
        {
            melonDS::Platform::Log(melonDS::Platform::Warn,
                "angle: LoadPackagedLibrary failed (egl=%p gles=%p err=%lu)",
                m_eglLib, m_glesLib, GetLastError());
            Shutdown();
            return false;
        }

        if (!LoadEglProcs())
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: missing EGL entry points");
            Shutdown();
            return false;
        }

        // Prefer explicit D3D11 ANGLE platform display if available.
        using GetPlatformDisplayExtFn = EGLDisplay (*)(EGLenum, void*, const EGLint*);
        auto getPlatformDisplayExt = reinterpret_cast<GetPlatformDisplayExtFn>(
            m_eglGetProcAddress("eglGetPlatformDisplayEXT"));

        if (getPlatformDisplayExt)
        {
            const EGLint displayAttribs[] = {
                EGL_PLATFORM_ANGLE_TYPE_ANGLE_V, EGL_PLATFORM_ANGLE_TYPE_D3D11_ANGLE_V,
                EGL_NONE_V
            };
            m_display = getPlatformDisplayExt(EGL_PLATFORM_ANGLE_ANGLE_V, nullptr, displayAttribs);
        }
        if (m_display == EGL_NO_DISPLAY_V)
            m_display = m_eglGetDisplay(nullptr);
        if (m_display == EGL_NO_DISPLAY_V)
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: eglGetDisplay failed");
            Shutdown();
            return false;
        }

        EGLint major = 0, minor = 0;
        if (!m_eglInitialize(m_display, &major, &minor))
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: eglInitialize failed (err=0x%X)", m_eglGetError());
            Shutdown();
            return false;
        }
        melonDS::Platform::Log(melonDS::Platform::Info, "angle: EGL %d.%d initialized", major, minor);

        if (m_eglBindAPI)
            m_eglBindAPI(EGL_OPENGL_ES_API_V);

        const EGLint configAttribs[] = {
            EGL_RENDERABLE_TYPE_V, EGL_OPENGL_ES3_BIT_V,
            EGL_SURFACE_TYPE_V, EGL_WINDOW_BIT_V,
            EGL_RED_SIZE_V, 8,
            EGL_GREEN_SIZE_V, 8,
            EGL_BLUE_SIZE_V, 8,
            EGL_ALPHA_SIZE_V, 8,
            EGL_DEPTH_SIZE_V, 24,
            EGL_STENCIL_SIZE_V, 8,
            EGL_NONE_V
        };
        EGLint numConfigs = 0;
        if (!m_eglChooseConfig(m_display, configAttribs, &m_config, 1, &numConfigs) || numConfigs < 1)
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: eglChooseConfig failed (err=0x%X)", m_eglGetError());
            Shutdown();
            return false;
        }

        // Try GLES 3.2 -> 3.1 -> 3.0 so melonDS GLRenderer can use 3.2 when supported.
        const EGLint tries[][2] = { {3, 2}, {3, 1}, {3, 0} };
        for (const auto& v : tries)
        {
            const EGLint ctxAttribs[] = {
                EGL_CONTEXT_MAJOR_VERSION_V, v[0],
                EGL_CONTEXT_MINOR_VERSION_V, v[1],
                EGL_NONE_V
            };
            m_context = m_eglCreateContext(m_display, m_config, EGL_NO_CONTEXT_V, ctxAttribs);
            if (m_context != EGL_NO_CONTEXT_V)
            {
                m_glesMajor = v[0];
                m_glesMinor = v[1];
                break;
            }
        }
        if (m_context == EGL_NO_CONTEXT_V)
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: eglCreateContext failed (err=0x%X)", m_eglGetError());
            Shutdown();
            return false;
        }

        m_panel = swapChainPanelUnknown;
        const EGLint surfAttribs[] = { EGL_NONE_V };
        m_surface = m_eglCreateWindowSurface(m_display, m_config, swapChainPanelUnknown, surfAttribs);
        if (m_surface == EGL_NO_SURFACE_V)
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: eglCreateWindowSurface failed (err=0x%X)", m_eglGetError());
            Shutdown();
            return false;
        }

        if (!m_eglMakeCurrent(m_display, m_surface, m_surface, m_context))
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: eglMakeCurrent failed (err=0x%X)", m_eglGetError());
            Shutdown();
            return false;
        }

        if (m_eglSwapInterval)
            m_eglSwapInterval(m_display, EGL_SWAP_INTERVAL_V);

        s_instance = this;
        if (!gladLoadGLLoader(&AnglePresenter::LoadGlProc))
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: gladLoadGLLoader failed");
            s_instance = nullptr;
            Shutdown();
            return false;
        }
        s_instance = nullptr;

        const char* glVer = reinterpret_cast<const char*>(glGetString(GL_VERSION));
        const char* glRenderer = reinterpret_cast<const char*>(glGetString(GL_RENDERER));
        melonDS::Platform::Log(melonDS::Platform::Info,
            "angle: GLES %d.%d context ready (%s | %s)",
            m_glesMajor, m_glesMinor, glVer ? glVer : "?", glRenderer ? glRenderer : "?");

        if (!InitBlitResources())
        {
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: blit shader init failed");
            Shutdown();
            return false;
        }

        m_initialized = true;
        return true;
    }

    void SetPanelSize(float widthDip, float heightDip)
    {
        if (widthDip <= 0.0f || heightDip <= 0.0f)
            return;
        m_viewportW = static_cast<int>(widthDip);
        m_viewportH = static_cast<int>(heightDip);
    }

    bool MakeCurrent()
    {
        if (!m_initialized || !m_eglMakeCurrent)
            return false;
        return m_eglMakeCurrent(m_display, m_surface, m_surface, m_context) != 0;
    }

    void QuerySurfaceSize(int& w, int& h) const
    {
        w = m_viewportW > 0 ? m_viewportW : Width;
        h = m_viewportH > 0 ? m_viewportH : Height;
        if (m_eglQuerySurface && m_display && m_surface)
        {
            EGLint sw = 0, sh = 0;
            if (m_eglQuerySurface(m_display, m_surface, EGL_WIDTH_V, &sw) && sw > 0)
                w = sw;
            if (m_eglQuerySurface(m_display, m_surface, EGL_HEIGHT_V, &sh) && sh > 0)
                h = sh;
        }
    }

    // Presents a pre-rendered GL texture (e.g. from melonDS GLRenderer) to the SwapChainPanel.
    bool PresentGlTexture(GLuint texId, bool swapRedBlue = false, bool flipY = false)
    {
        if (!m_initialized || !MakeCurrent())
            return false;
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texId);
        return PresentBoundTexture(swapRedBlue, flipY);
    }

    // Presents whichever texture is currently bound to GL_TEXTURE0 on the current EGL context.
    bool PresentBoundTexture(bool swapRedBlue = false, bool flipY = false)
    {
        if (!m_initialized)
            return false;

        int vw = 0, vh = 0;
        QuerySurfaceSize(vw, vh);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, vw, vh);
        glDisable(GL_DEPTH_TEST);
        glDisable(GL_STENCIL_TEST);
        glDisable(GL_BLEND);

        glUseProgram(m_blitProgram);
        if (m_blitTexLoc >= 0) glUniform1i(m_blitTexLoc, 0);
        if (m_blitSwapLoc >= 0) glUniform1i(m_blitSwapLoc, swapRedBlue ? 1 : 0);
        if (m_blitFlipLoc >= 0) glUniform1i(m_blitFlipLoc, flipY ? 1 : 0);

        glBindVertexArray(m_blitVao);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        glBindVertexArray(0);

        return m_eglSwapBuffers(m_display, m_surface) != 0;
    }

    // Uploads 256x384 BGRA framebuffers from SoftRenderer and presents via ANGLE.
    bool PresentCpuFrame(const uint32_t* top, const uint32_t* bottom)
    {
        if (!m_initialized || !MakeCurrent())
            return false;

        const size_t screenBytes = static_cast<size_t>(Width) * ScreenHeight * sizeof(uint32_t);
        if (m_uploadBuf.size() != Width * Height)
            m_uploadBuf.resize(Width * Height);

        if (top) std::memcpy(m_uploadBuf.data(), top, screenBytes);
        else std::memset(m_uploadBuf.data(), 0, screenBytes);
        if (bottom) std::memcpy(m_uploadBuf.data() + Width * ScreenHeight, bottom, screenBytes);
        else std::memset(m_uploadBuf.data() + Width * ScreenHeight, 0, screenBytes);

        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, m_cpuTex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, Width, Height, GL_RGBA, GL_UNSIGNED_BYTE, m_uploadBuf.data());

        // SoftRenderer stores 0xAARRGGBB (BGRA bytes in memory), so swap R/B in shader.
        return PresentGlTexture(m_cpuTex, true);
    }

    void Shutdown()
    {
        if (m_initialized && m_eglMakeCurrent && m_display && m_surface && m_context)
        {
            if (m_eglMakeCurrent(m_display, m_surface, m_surface, m_context))
            {
                if (m_cpuTex) { glDeleteTextures(1, &m_cpuTex); m_cpuTex = 0; }
                if (m_blitVao) { glDeleteVertexArrays(1, &m_blitVao); m_blitVao = 0; }
                if (m_blitProgram) { glDeleteProgram(m_blitProgram); m_blitProgram = 0; }
            }
        }

        if (m_display != EGL_NO_DISPLAY_V)
        {
            if (m_eglMakeCurrent)
                m_eglMakeCurrent(m_display, EGL_NO_SURFACE_V, EGL_NO_SURFACE_V, EGL_NO_CONTEXT_V);
            if (m_surface != EGL_NO_SURFACE_V && m_eglDestroySurface)
                m_eglDestroySurface(m_display, m_surface);
            if (m_context != EGL_NO_CONTEXT_V && m_eglDestroyContext)
                m_eglDestroyContext(m_display, m_context);
            if (m_eglTerminate)
                m_eglTerminate(m_display);
        }

        m_surface = EGL_NO_SURFACE_V;
        m_context = EGL_NO_CONTEXT_V;
        m_display = EGL_NO_DISPLAY_V;
        m_config = nullptr;
        m_panel.Reset();

        if (m_glesLib) { FreeLibrary(m_glesLib); m_glesLib = nullptr; }
        if (m_eglLib) { FreeLibrary(m_eglLib); m_eglLib = nullptr; }
        m_glesMajor = 0;
        m_glesMinor = 0;
        m_initialized = false;
    }

    bool IsInitialized() const { return m_initialized; }
    int GlesMajor() const { return m_glesMajor; }
    int GlesMinor() const { return m_glesMinor; }

private:
    static inline AnglePresenter* s_instance = nullptr;

    static void* LoadGlProc(const char* name)
    {
        if (!s_instance || !name)
            return nullptr;
        void* p = s_instance->m_eglGetProcAddress ? s_instance->m_eglGetProcAddress(name) : nullptr;
        if (!p && s_instance->m_glesLib)
            p = reinterpret_cast<void*>(GetProcAddress(s_instance->m_glesLib, name));
        return p;
    }

    bool LoadEglProcs()
    {
        auto load = [this](const char* name) -> void* {
            return reinterpret_cast<void*>(GetProcAddress(m_eglLib, name));
        };
        m_eglGetProcAddress = reinterpret_cast<void* (*)(const char*)>(load("eglGetProcAddress"));
        m_eglGetDisplay = reinterpret_cast<EGLDisplay (*)(EGLNativeDisplayType)>(load("eglGetDisplay"));
        m_eglInitialize = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLint*, EGLint*)>(load("eglInitialize"));
        m_eglTerminate = reinterpret_cast<EGLBoolean (*)(EGLDisplay)>(load("eglTerminate"));
        m_eglBindAPI = reinterpret_cast<EGLBoolean (*)(EGLenum)>(load("eglBindAPI"));
        m_eglChooseConfig = reinterpret_cast<EGLBoolean (*)(EGLDisplay, const EGLint*, EGLConfig*, EGLint, EGLint*)>(load("eglChooseConfig"));
        m_eglCreateContext = reinterpret_cast<EGLContext (*)(EGLDisplay, EGLConfig, EGLContext, const EGLint*)>(load("eglCreateContext"));
        m_eglDestroyContext = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLContext)>(load("eglDestroyContext"));
        m_eglCreateWindowSurface = reinterpret_cast<EGLSurface (*)(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint*)>(load("eglCreateWindowSurface"));
        m_eglDestroySurface = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface)>(load("eglDestroySurface"));
        m_eglMakeCurrent = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface, EGLSurface, EGLContext)>(load("eglMakeCurrent"));
        m_eglSwapBuffers = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface)>(load("eglSwapBuffers"));
        m_eglSwapInterval = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLint)>(load("eglSwapInterval"));
        m_eglQuerySurface = reinterpret_cast<EGLBoolean (*)(EGLDisplay, EGLSurface, EGLint, EGLint*)>(load("eglQuerySurface"));
        m_eglGetError = reinterpret_cast<EGLint (*)()>(load("eglGetError"));

        return m_eglGetProcAddress && m_eglGetDisplay && m_eglInitialize &&
               m_eglChooseConfig && m_eglCreateContext && m_eglCreateWindowSurface &&
               m_eglMakeCurrent && m_eglSwapBuffers && m_eglGetError;
    }

    bool InitBlitResources()
    {
        const char* vsSrc = R"(#version 300 es
out vec2 vUv;
void main() {
    vec2 pos = vec2((gl_VertexID == 1 || gl_VertexID == 3) ? 1.0 : -1.0,
                    (gl_VertexID >= 2) ? -1.0 : 1.0);
    vUv = vec2((pos.x + 1.0) * 0.5, (1.0 - pos.y) * 0.5);
    gl_Position = vec4(pos, 0.0, 1.0);
}
)";
        const char* fsSrc = R"(#version 300 es
precision mediump float;
in vec2 vUv;
uniform sampler2D uTex;
uniform int uSwapRB;
uniform int uFlipY;
out vec4 oColor;
void main() {
    vec2 uv = uFlipY != 0 ? vec2(vUv.x, 1.0 - vUv.y) : vUv;
    vec4 c = texture(uTex, uv);
    if (uSwapRB != 0)
        c = c.bgra;
    oColor = vec4(c.rgb, 1.0);
}
)";
        GLuint vs = CompileShader(GL_VERTEX_SHADER, vsSrc);
        GLuint fs = CompileShader(GL_FRAGMENT_SHADER, fsSrc);
        if (!vs || !fs)
        {
            if (vs) glDeleteShader(vs);
            if (fs) glDeleteShader(fs);
            return false;
        }

        m_blitProgram = glCreateProgram();
        glAttachShader(m_blitProgram, vs);
        glAttachShader(m_blitProgram, fs);
        glLinkProgram(m_blitProgram);
        glDeleteShader(vs);
        glDeleteShader(fs);

        GLint linked = 0;
        glGetProgramiv(m_blitProgram, GL_LINK_STATUS, &linked);
        if (!linked)
        {
            char log[512] = {};
            glGetProgramInfoLog(m_blitProgram, sizeof(log), nullptr, log);
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: blit link error: %s", log);
            glDeleteProgram(m_blitProgram);
            m_blitProgram = 0;
            return false;
        }

        m_blitTexLoc = glGetUniformLocation(m_blitProgram, "uTex");
        m_blitSwapLoc = glGetUniformLocation(m_blitProgram, "uSwapRB");
        m_blitFlipLoc = glGetUniformLocation(m_blitProgram, "uFlipY");

        glGenVertexArrays(1, &m_blitVao);

        glGenTextures(1, &m_cpuTex);
        glBindTexture(GL_TEXTURE_2D, m_cpuTex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, Width, Height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        return true;
    }

    static GLuint CompileShader(GLenum type, const char* src)
    {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok)
        {
            char log[512] = {};
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            melonDS::Platform::Log(melonDS::Platform::Warn, "angle: shader compile error: %s", log);
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    bool m_initialized = false;
    int m_glesMajor = 0;
    int m_glesMinor = 0;
    int m_viewportW = Width;
    int m_viewportH = Height;

    HMODULE m_eglLib = nullptr;
    HMODULE m_glesLib = nullptr;
    EGLDisplay m_display = EGL_NO_DISPLAY_V;
    EGLConfig m_config = nullptr;
    EGLContext m_context = EGL_NO_CONTEXT_V;
    EGLSurface m_surface = EGL_NO_SURFACE_V;
    Microsoft::WRL::ComPtr<IUnknown> m_panel;

    void* (*m_eglGetProcAddress)(const char*) = nullptr;
    EGLDisplay (*m_eglGetDisplay)(EGLNativeDisplayType) = nullptr;
    EGLBoolean (*m_eglInitialize)(EGLDisplay, EGLint*, EGLint*) = nullptr;
    EGLBoolean (*m_eglTerminate)(EGLDisplay) = nullptr;
    EGLBoolean (*m_eglBindAPI)(EGLenum) = nullptr;
    EGLBoolean (*m_eglChooseConfig)(EGLDisplay, const EGLint*, EGLConfig*, EGLint, EGLint*) = nullptr;
    EGLContext (*m_eglCreateContext)(EGLDisplay, EGLConfig, EGLContext, const EGLint*) = nullptr;
    EGLBoolean (*m_eglDestroyContext)(EGLDisplay, EGLContext) = nullptr;
    EGLSurface (*m_eglCreateWindowSurface)(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint*) = nullptr;
    EGLBoolean (*m_eglDestroySurface)(EGLDisplay, EGLSurface) = nullptr;
    EGLBoolean (*m_eglMakeCurrent)(EGLDisplay, EGLSurface, EGLSurface, EGLContext) = nullptr;
    EGLBoolean (*m_eglSwapBuffers)(EGLDisplay, EGLSurface) = nullptr;
    EGLBoolean (*m_eglSwapInterval)(EGLDisplay, EGLint) = nullptr;
    EGLBoolean (*m_eglQuerySurface)(EGLDisplay, EGLSurface, EGLint, EGLint*) = nullptr;
    EGLint (*m_eglGetError)() = nullptr;

    GLuint m_blitProgram = 0;
    GLint m_blitTexLoc = -1;
    GLint m_blitSwapLoc = -1;
    GLint m_blitFlipLoc = -1;
    GLuint m_blitVao = 0;
    GLuint m_cpuTex = 0;
    std::vector<uint32_t> m_uploadBuf;
};
