#include "Engine/UI/UiBackend.h"
#include "System/Core/Logger.h"

#include <imgui.h>
#include <imgui_impl_dx12.h>
#include <imgui_impl_win32.h>

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace Engine::UI
{
    namespace
    {
        void ApplyBaseDarkTheme()
        {
            ImGui::StyleColorsDark();
            ImGuiStyle& style = ImGui::GetStyle();
            style.WindowRounding = 5.0f;
            style.ChildRounding = 4.0f;
            style.FrameRounding = 4.0f;
            style.PopupRounding = 5.0f;
            style.ScrollbarRounding = 6.0f;
            style.GrabRounding = 4.0f;
            style.TabRounding = 5.0f;
            style.WindowBorderSize = 1.0f;
            style.FrameBorderSize = 0.0f;
            style.WindowPadding = ImVec2(9.0f, 8.0f);
            style.FramePadding = ImVec2(7.0f, 4.0f);
            style.ItemSpacing = ImVec2(7.0f, 5.0f);
            style.IndentSpacing = 16.0f;

            ImVec4* c = style.Colors;
            c[ImGuiCol_Text]                 = ImVec4(0.92f, 0.94f, 0.97f, 1.00f);
            c[ImGuiCol_TextDisabled]         = ImVec4(0.55f, 0.60f, 0.68f, 1.00f);
            c[ImGuiCol_WindowBg]             = ImVec4(0.095f, 0.110f, 0.138f, 0.96f);
            c[ImGuiCol_ChildBg]              = ImVec4(0.080f, 0.092f, 0.118f, 0.88f);
            c[ImGuiCol_PopupBg]              = ImVec4(0.110f, 0.128f, 0.162f, 0.98f);
            c[ImGuiCol_Border]               = ImVec4(0.21f, 0.25f, 0.33f, 0.85f);
            c[ImGuiCol_FrameBg]              = ImVec4(0.145f, 0.170f, 0.218f, 1.00f);
            c[ImGuiCol_FrameBgHovered]       = ImVec4(0.200f, 0.238f, 0.305f, 1.00f);
            c[ImGuiCol_FrameBgActive]        = ImVec4(0.230f, 0.280f, 0.365f, 1.00f);
            c[ImGuiCol_TitleBg]              = ImVec4(0.075f, 0.088f, 0.112f, 1.00f);
            c[ImGuiCol_TitleBgActive]        = ImVec4(0.110f, 0.138f, 0.188f, 1.00f);
            c[ImGuiCol_MenuBarBg]            = ImVec4(0.078f, 0.092f, 0.120f, 1.00f);
            c[ImGuiCol_Header]               = ImVec4(0.165f, 0.215f, 0.305f, 0.90f);
            c[ImGuiCol_HeaderHovered]        = ImVec4(0.220f, 0.335f, 0.520f, 0.95f);
            c[ImGuiCol_HeaderActive]         = ImVec4(0.240f, 0.420f, 0.680f, 1.00f);
            c[ImGuiCol_Button]               = ImVec4(0.175f, 0.215f, 0.285f, 1.00f);
            c[ImGuiCol_ButtonHovered]        = ImVec4(0.245f, 0.325f, 0.455f, 1.00f);
            c[ImGuiCol_ButtonActive]         = ImVec4(0.200f, 0.430f, 0.720f, 1.00f);
            c[ImGuiCol_Tab]                  = ImVec4(0.115f, 0.135f, 0.175f, 1.00f);
            c[ImGuiCol_TabHovered]           = ImVec4(0.230f, 0.430f, 0.720f, 0.95f);
            c[ImGuiCol_TabSelected]          = ImVec4(0.185f, 0.375f, 0.640f, 1.00f);
            c[ImGuiCol_TabDimmed]            = ImVec4(0.095f, 0.112f, 0.145f, 1.00f);
            c[ImGuiCol_TabDimmedSelected]    = ImVec4(0.145f, 0.240f, 0.390f, 1.00f);
            c[ImGuiCol_DockingPreview]       = ImVec4(0.24f, 0.56f, 0.92f, 0.72f);
            c[ImGuiCol_DockingEmptyBg]       = ImVec4(0.06f, 0.07f, 0.09f, 0.00f);
            c[ImGuiCol_SliderGrab]           = ImVec4(0.32f, 0.62f, 0.95f, 1.00f);
            c[ImGuiCol_SliderGrabActive]     = ImVec4(0.42f, 0.72f, 1.00f, 1.00f);
            c[ImGuiCol_CheckMark]            = ImVec4(0.38f, 0.78f, 1.00f, 1.00f);
            c[ImGuiCol_Separator]            = ImVec4(0.22f, 0.26f, 0.34f, 0.75f);
        }

        UIFontSet LoadGameAndEditorFonts(ImGuiIO& io)
        {
            constexpr const char* kCandidateFonts[] =
            {
                "C:/Windows/Fonts/YuGothM.ttc",
                "C:/Windows/Fonts/BIZ-UDGothicR.ttc",
                "C:/Windows/Fonts/meiryo.ttc",
                "C:/Windows/Fonts/msgothic.ttc"
            };

            ImFontConfig cfg{};
            cfg.OversampleH = 2;
            cfg.OversampleV = 2;
            cfg.PixelSnapH = true;

            for (const char* path : kCandidateFonts)
            {
                if (std::filesystem::exists(path))
                {
                    if (ImFont* font = io.Fonts->AddFontFromFileTTF(path, 16.0f, &cfg, io.Fonts->GetGlyphRangesJapanese()))
                    {
                        io.FontDefault = font;
                        ENGINE_LOG_INFO("UI", std::string("Loaded Japanese UI font: ") + path);
                        break;
                    }
                }
            }
            if (!io.FontDefault)
            {
                ENGINE_LOG_WARN("UI", "Japanese system font not found; falling back to default ImGui font.");
            }

            // Load dedicated high-precision SF Game HUD font stack (Display / Telemetry / Body)
            auto loadMergedHudFont = [&](const char* const* latinPaths, std::size_t latinCount,
                                         const char* const* jpPaths, std::size_t jpCount,
                                         float baseSize) -> ImFont*
            {
                ImFontConfig baseCfg{};
                baseCfg.OversampleH = 2;
                baseCfg.OversampleV = 2;
                baseCfg.PixelSnapH = false;

                ImFont* loaded = nullptr;
                for (std::size_t i = 0; i < latinCount; ++i)
                {
                    if (std::filesystem::exists(latinPaths[i]))
                    {
                        loaded = io.Fonts->AddFontFromFileTTF(latinPaths[i], baseSize, &baseCfg, io.Fonts->GetGlyphRangesDefault());
                        if (loaded)
                        {
                            ENGINE_LOG_INFO("UI", std::string("Loaded Game HUD font: ") + latinPaths[i]);
                            break;
                        }
                    }
                }
                if (!loaded)
                {
                    return io.FontDefault;
                }

                ImFontConfig mergeCfg{};
                mergeCfg.MergeMode = true;
                mergeCfg.OversampleH = 2;
                mergeCfg.OversampleV = 2;
                mergeCfg.PixelSnapH = false;
                mergeCfg.GlyphOffset = ImVec2(0.0f, 1.0f);

                for (std::size_t i = 0; i < jpCount; ++i)
                {
                    if (std::filesystem::exists(jpPaths[i]))
                    {
                        if (io.Fonts->AddFontFromFileTTF(jpPaths[i], baseSize * 0.94f, &mergeCfg, io.Fonts->GetGlyphRangesJapanese()))
                        {
                            break;
                        }
                    }
                }
                return loaded;
            };

            constexpr const char* kDisplayLatin[] = {
                "C:/Windows/Fonts/bahnschrift.ttf",
                "C:/Windows/Fonts/segoeuib.ttf",
                "C:/Windows/Fonts/arialbd.ttf"
            };
            constexpr const char* kDisplayJP[] = {
                "C:/Windows/Fonts/YuGothB.ttc",
                "C:/Windows/Fonts/meiryob.ttc",
                "C:/Windows/Fonts/YuGothM.ttc"
            };
            constexpr const char* kTelemetryLatin[] = {
                "C:/Windows/Fonts/consolab.ttf",
                "C:/Windows/Fonts/bahnschrift.ttf",
                "C:/Windows/Fonts/consola.ttf"
            };
            constexpr const char* kBodyLatin[] = {
                "C:/Windows/Fonts/seguisb.ttf",
                "C:/Windows/Fonts/bahnschrift.ttf",
                "C:/Windows/Fonts/segoeui.ttf"
            };
            constexpr const char* kBodyJP[] = {
                "C:/Windows/Fonts/YuGothB.ttc",
                "C:/Windows/Fonts/YuGothM.ttc",
                "C:/Windows/Fonts/meiryo.ttc"
            };

            // Load multi-tier native-sized fonts to eliminate blurry upscaling & crushed downscaling.
            // Note: Hero (84px) uses Latin-only glyphs (Rank S/A/B/C, digits, EIDOLON) to keep font atlas compact!
            auto loadLatinOnlyFont = [&](const char* const* latinPaths, std::size_t latinCount, float baseSize) -> ImFont*
            {
                ImFontConfig baseCfg{};
                baseCfg.OversampleH = 2;
                baseCfg.OversampleV = 2;
                baseCfg.PixelSnapH = false;
                for (std::size_t i = 0; i < latinCount; ++i)
                {
                    if (std::filesystem::exists(latinPaths[i]))
                    {
                        if (ImFont* f = io.Fonts->AddFontFromFileTTF(latinPaths[i], baseSize, &baseCfg, io.Fonts->GetGlyphRangesDefault()))
                        {
                            return f;
                        }
                    }
                }
                return io.FontDefault;
            };

            UIFontSet hudFonts{};
            hudFonts.Small     = loadMergedHudFont(kBodyLatin,      3, kBodyJP,    3, 14.0f);
            hudFonts.Telemetry = loadMergedHudFont(kTelemetryLatin, 3, kBodyJP,    3, 16.0f);
            hudFonts.Body      = loadMergedHudFont(kBodyLatin,      3, kBodyJP,    3, 18.0f);
            hudFonts.Subhead   = loadMergedHudFont(kDisplayLatin,   3, kDisplayJP, 3, 24.0f);
            hudFonts.Display   = loadMergedHudFont(kDisplayLatin,   3, kDisplayJP, 3, 34.0f);
            hudFonts.Large     = loadLatinOnlyFont(kDisplayLatin,   3, 54.0f);
            hudFonts.Hero      = loadLatinOnlyFont(kDisplayLatin,   3, 84.0f);
            return hudFonts;
        }

        void SRVDescriptorAllocCallback(
            ImGui_ImplDX12_InitInfo* info,
            D3D12_CPU_DESCRIPTOR_HANDLE* outCPUDescHandle,
            D3D12_GPU_DESCRIPTOR_HANDLE* outGPUDescHandle)
        {
            auto* heap = static_cast<System::RHI::DescriptorHeap*>(info->UserData);
            const auto alloc = heap->Allocate();
            *outCPUDescHandle = alloc.CPUHandle;
            *outGPUDescHandle = alloc.GPUHandle;
        }

        void SRVDescriptorFreeCallback(
            ImGui_ImplDX12_InitInfo* info,
            D3D12_CPU_DESCRIPTOR_HANDLE cpuDescHandle,
            D3D12_GPU_DESCRIPTOR_HANDLE /*gpuDescHandle*/)
        {
            auto* heap = static_cast<System::RHI::DescriptorHeap*>(info->UserData);
            const D3D12_CPU_DESCRIPTOR_HANDLE start = heap->GetNative()->GetCPUDescriptorHandleForHeapStart();
            const Engine::u32 size = heap->GetDescriptorSize();
            if (size > 0 && cpuDescHandle.ptr >= start.ptr)
            {
                const Engine::u32 index = static_cast<Engine::u32>((cpuDescHandle.ptr - start.ptr) / size);
                heap->Free(index);
            }
        }
    } // namespace

    UiBackend::~UiBackend()
    {
        Shutdown();
    }

    bool UiBackend::Initialize(
        HWND hwnd,
        System::RHI::GraphicsDevice& graphicsDevice,
        bool enableEditorDocking,
        const std::filesystem::path& iniFilePath)
    {
        if (m_initialized)
        {
            return true;
        }

        m_graphicsDevice = &graphicsDevice;

        IMGUI_CHECKVERSION();
        ImGui::CreateContext();

        ImGuiIO& io = ImGui::GetIO();
        if (enableEditorDocking && !iniFilePath.empty())
        {
            m_iniFilePathStorage = iniFilePath.string();
            io.IniFilename = m_iniFilePathStorage.c_str();
        }
        else
        {
            m_iniFilePathStorage.clear();
            io.IniFilename = nullptr;
        }

        io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
        if (enableEditorDocking)
        {
            io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;
        }

        ApplyBaseDarkTheme();
        m_fontSet = LoadGameAndEditorFonts(io);

        if (!ImGui_ImplWin32_Init(hwnd))
        {
            ENGINE_LOG_ERROR("UI", "ImGui_ImplWin32_Init failed.");
            ImGui::DestroyContext();
            m_graphicsDevice = nullptr;
            return false;
        }

        ImGui_ImplDX12_InitInfo initInfo{};
        initInfo.Device = graphicsDevice.GetDevice();
        initInfo.CommandQueue = graphicsDevice.GetCommandQueue();
        initInfo.NumFramesInFlight = static_cast<int>(System::RHI::kFrameCount);
        initInfo.RTVFormat = graphicsDevice.GetBackBufferFormat();
        initInfo.DSVFormat = graphicsDevice.GetDepthBufferFormat();
        initInfo.SrvDescriptorHeap = graphicsDevice.GetSRVHeap().GetNative();
        initInfo.SrvDescriptorAllocFn = &SRVDescriptorAllocCallback;
        initInfo.SrvDescriptorFreeFn = &SRVDescriptorFreeCallback;
        initInfo.UserData = &graphicsDevice.GetSRVHeap();

        if (!ImGui_ImplDX12_Init(&initInfo))
        {
            ENGINE_LOG_ERROR("UI", "ImGui_ImplDX12_Init failed.");
            ImGui_ImplWin32_Shutdown();
            ImGui::DestroyContext();
            m_graphicsDevice = nullptr;
            return false;
        }

        m_initialized = true;
        ENGINE_LOG_INFO("UI", enableEditorDocking
            ? "UiBackend initialized (Runtime HUD + Editor Docking)."
            : "UiBackend initialized (Standalone Release Runtime HUD).");
        return true;
    }

    void UiBackend::Shutdown()
    {
        if (!m_initialized)
        {
            return;
        }

        if (m_graphicsDevice)
        {
            m_graphicsDevice->WaitForGPU();
            if (m_splashSRV.IsValid())
            {
                m_graphicsDevice->GetSRVHeap().Free(m_splashSRV);
            }
        }
        m_splashSRV = {};
        m_splashTexture.Reset();
        m_fontSet = {};
        m_splashLoadAttempted = false;

        ImGui_ImplDX12_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        m_graphicsDevice = nullptr;
        m_initialized = false;
    }

    bool UiBackend::WantsMouseCapture() const noexcept
    {
        if (!m_initialized)
        {
            return false;
        }
        return ImGui::GetIO().WantCaptureMouse;
    }

    bool UiBackend::WantsKeyboardCapture() const noexcept
    {
        if (!m_initialized)
        {
            return false;
        }
        return ImGui::GetIO().WantCaptureKeyboard;
    }

    bool UiBackend::HandleWin32Message(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam, LRESULT& outResult)
    {
        if (!m_initialized)
        {
            return false;
        }
        if (ImGui_ImplWin32_WndProcHandler(hwnd, msg, wParam, lParam))
        {
            outResult = TRUE;
            return true;
        }
        return false;
    }

    void UiBackend::BeginFrame()
    {
        if (!m_initialized)
        {
            return;
        }
        ImGui_ImplDX12_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
    }

    void UiBackend::RenderDrawData(ID3D12GraphicsCommandList* commandList)
    {
        if (!m_initialized || !commandList)
        {
            return;
        }
        ImGui::Render();
        ImGui_ImplDX12_RenderDrawData(ImGui::GetDrawData(), commandList);
    }

    void UiBackend::RenderSplashFrame(
        System::RHI::GraphicsDevice& graphicsDevice,
        f32 progress,
        const std::string& statusText,
        const std::filesystem::path& splashImagePath,
        const char* subtitleText)
    {
        if (!m_initialized)
        {
            return;
        }

        // Pump Win32 messages so the splash window stays responsive during heavy init
        MSG msg{};
        while (::PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE))
        {
            ::TranslateMessage(&msg);
            ::DispatchMessageW(&msg);
        }

        if (!m_splashLoadAttempted)
        {
            m_splashLoadAttempted = true;
            if (!splashImagePath.empty() && std::filesystem::exists(splashImagePath))
            {
                graphicsDevice.LoadTexture2DFromFile(splashImagePath, m_splashTexture, m_splashSRV, false);
            }
        }

        BeginFrame();

        const ImGuiViewport* vp = ImGui::GetMainViewport();
        const ImVec2 winPos = vp->Pos;
        const ImVec2 winSize = vp->Size;

        ImGui::SetNextWindowPos(winPos);
        ImGui::SetNextWindowSize(winSize);
        const ImGuiWindowFlags bgFlags =
            ImGuiWindowFlags_NoDecoration |
            ImGuiWindowFlags_NoInputs |
            ImGuiWindowFlags_NoNav |
            ImGuiWindowFlags_NoBringToFrontOnFocus |
            ImGuiWindowFlags_NoBackground |
            ImGuiWindowFlags_NoDocking;

        if (ImGui::Begin("##SplashCardWindow", nullptr, bgFlags))
        {
            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 p0 = winPos;
            const ImVec2 p1(winPos.x + winSize.x, winPos.y + winSize.y);

            // Deep Obsidian gradient backdrop
            dl->AddRectFilledMultiColor(
                p0, p1,
                IM_COL32(7, 10, 16, 255),
                IM_COL32(10, 14, 22, 255),
                IM_COL32(5, 8, 13, 255),
                IM_COL32(6, 9, 15, 255));

            // Razor-thin hairline outer frame + precision corner L-brackets
            dl->AddRect(p0, p1, IM_COL32(72, 225, 255, 70), 0.0f, 0, 1.0f);
            const float brk = 14.0f;
            const ImU32 brkCol = IM_COL32(95, 232, 255, 220);
            dl->AddLine(ImVec2(p0.x + 10.0f, p0.y + 10.0f), ImVec2(p0.x + 10.0f + brk, p0.y + 10.0f), brkCol, 1.5f);
            dl->AddLine(ImVec2(p0.x + 10.0f, p0.y + 10.0f), ImVec2(p0.x + 10.0f, p0.y + 10.0f + brk), brkCol, 1.5f);
            dl->AddLine(ImVec2(p1.x - 10.0f, p0.y + 10.0f), ImVec2(p1.x - 10.0f - brk, p0.y + 10.0f), brkCol, 1.5f);
            dl->AddLine(ImVec2(p1.x - 10.0f, p0.y + 10.0f), ImVec2(p1.x - 10.0f, p0.y + 10.0f + brk), brkCol, 1.5f);
            dl->AddLine(ImVec2(p0.x + 10.0f, p1.y - 10.0f), ImVec2(p0.x + 10.0f + brk, p1.y - 10.0f), brkCol, 1.5f);
            dl->AddLine(ImVec2(p0.x + 10.0f, p1.y - 10.0f), ImVec2(p0.x + 10.0f, p1.y - 10.0f - brk), brkCol, 1.5f);
            dl->AddLine(ImVec2(p1.x - 10.0f, p1.y - 10.0f), ImVec2(p1.x - 10.0f - brk, p1.y - 10.0f), brkCol, 1.5f);
            dl->AddLine(ImVec2(p1.x - 10.0f, p1.y - 10.0f), ImVec2(p1.x - 10.0f, p1.y - 10.0f - brk), brkCol, 1.5f);

            ImFont* dispFont = m_fontSet.Display ? m_fontSet.Display : ImGui::GetFont();
            ImFont* teleFont = m_fontSet.Telemetry ? m_fontSet.Telemetry : ImGui::GetFont();

            const float padX = 28.0f;
            const float padTop = 24.0f;
            const float contentW = std::max(100.0f, winSize.x - padX * 2.0f);
            const float imgH = std::min(contentW * (9.0f / 16.0f), std::max(120.0f, winSize.y - 148.0f));
            const ImVec2 imgMin(p0.x + padX, p0.y + padTop);
            const ImVec2 imgMax(imgMin.x + contentW, imgMin.y + imgH);

            if (m_splashTexture && m_splashSRV.IsValid())
            {
                dl->AddImage(static_cast<ImTextureID>(m_splashSRV.GPUHandle.ptr), imgMin, imgMax);
                dl->AddRectFilledMultiColor(
                    ImVec2(imgMin.x, imgMax.y - 72.0f), imgMax,
                    IM_COL32(6, 9, 15, 0), IM_COL32(6, 9, 15, 0),
                    IM_COL32(6, 9, 15, 225), IM_COL32(6, 9, 15, 225));
            }
            else
            {
                dl->AddRectFilledMultiColor(
                    imgMin, imgMax,
                    IM_COL32(10, 16, 26, 255), IM_COL32(14, 24, 38, 255),
                    IM_COL32(7, 11, 18, 255), IM_COL32(8, 12, 20, 255));
            }
            dl->AddRect(imgMin, imgMax, IM_COL32(230, 242, 255, 55), 0.0f, 0, 1.0f);

            // Overlay sharp EIDOLON // SEVER title stamp at bottom-left of key visual artwork
            const float titleX = imgMin.x + 18.0f;
            const float titleY = imgMax.y - 54.0f;
            dl->AddText(dispFont, 30.0f, ImVec2(titleX + 1.5f, titleY + 1.5f), IM_COL32(0, 0, 0, 210), "EIDOLON");
            dl->AddText(dispFont, 30.0f, ImVec2(titleX, titleY), IM_COL32(246, 250, 255, 252), "EIDOLON");
            const ImVec2 eidSz = dispFont->CalcTextSizeA(30.0f, FLT_MAX, 0.0f, "EIDOLON");
            dl->AddText(dispFont, 26.0f, ImVec2(titleX + eidSz.x + 12.0f, titleY + 3.0f), IM_COL32(242, 48, 78, 248), "//");
            const ImVec2 slSz = dispFont->CalcTextSizeA(26.0f, FLT_MAX, 0.0f, "//");
            dl->AddText(dispFont, 30.0f, ImVec2(titleX + eidSz.x + 22.0f + slSz.x, titleY), IM_COL32(118, 238, 255, 252), "SEVER");
            const char* subLabel = (subtitleText && subtitleText[0] != '\0')
                ? subtitleText
                : "DIRECTX 12 ENGINE  //  NEURAL LINK BOOT";
            dl->AddText(teleFont, 11.5f, ImVec2(titleX + 1.0f, imgMax.y - 20.0f), IM_COL32(148, 224, 248, 215), subLabel);

            const float clampedProg = std::clamp(progress, 0.0f, 1.0f);
            const float barY = imgMax.y + 34.0f;
            const float barH = 4.0f;

            // Status text & right-aligned digital percentage
            dl->AddText(teleFont, 13.0f, ImVec2(imgMin.x, barY - 22.0f), IM_COL32(198, 214, 232, 235), statusText.c_str());
            char pctBuf[32]{};
            std::snprintf(pctBuf, sizeof(pctBuf), "%03d%%", static_cast<int>(std::round(clampedProg * 100.0f)));
            const ImVec2 pctSz = teleFont->CalcTextSizeA(15.0f, FLT_MAX, 0.0f, pctBuf);
            dl->AddText(teleFont, 15.0f, ImVec2(imgMax.x - pctSz.x, barY - 24.0f), IM_COL32(115, 236, 255, 255), pctBuf);

            // Razor-thin glowing Astral progress track
            dl->AddRectFilled(ImVec2(imgMin.x, barY), ImVec2(imgMax.x, barY + barH), IM_COL32(24, 34, 48, 220));
            const float fillX = imgMin.x + contentW * clampedProg;
            if (clampedProg > 0.001f)
            {
                dl->AddRectFilledMultiColor(
                    ImVec2(imgMin.x, barY), ImVec2(fillX, barY + barH),
                    IM_COL32(26, 126, 210, 255), IM_COL32(110, 242, 255, 255),
                    IM_COL32(110, 242, 255, 255), IM_COL32(26, 126, 210, 255));
                dl->AddRectFilled(ImVec2(fillX - 4.0f, barY - 2.0f), ImVec2(fillX + 2.0f, barY + barH + 2.0f), IM_COL32(245, 253, 255, 245));
                dl->AddCircleFilled(ImVec2(fillX, barY + barH * 0.5f), 8.0f, IM_COL32(82, 232, 255, 55), 14);
            }

            // Subtle footer telemetry
            dl->AddLine(ImVec2(imgMin.x, barY + 20.0f), ImVec2(imgMax.x, barY + 20.0f), IM_COL32(255, 255, 255, 20), 1.0f);
            dl->AddText(teleFont, 11.0f, ImVec2(imgMin.x, barY + 28.0f), IM_COL32(118, 138, 162, 190), "ASTRAL CORE PIPELINE  ·  SHADER MODEL 6.0  ·  MULTI-THREADED STREAMING");
        }
        ImGui::End();

        graphicsDevice.BeginFrame();
        ID3D12GraphicsCommandList* cmdList = graphicsDevice.GetCommandList();
        if (cmdList)
        {
            const D3D12_CPU_DESCRIPTOR_HANDLE rtv = graphicsDevice.GetCurrentRTVHandle();
            const float clearCol[4] = { 18.0f / 255.0f, 22.0f / 255.0f, 28.0f / 255.0f, 1.0f };
            cmdList->ClearRenderTargetView(rtv, clearCol, 0, nullptr);

            ID3D12DescriptorHeap* heaps[] = { graphicsDevice.GetSRVHeap().GetNative() };
            cmdList->SetDescriptorHeaps(1, heaps);

            RenderDrawData(cmdList);
        }
        graphicsDevice.EndFrame();
    }
} // namespace Engine::UI
