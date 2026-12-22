// dear imgui
// (tests: viewports)

#define _CRT_SECURE_NO_WARNINGS
#include <limits.h>
#define IMGUI_DEFINE_MATH_OPERATORS
#include "imgui.h"
#include "imgui_internal.h"
#include "imgui_test_engine/imgui_te_engine.h"      // IM_REGISTER_TEST()
#include "imgui_test_engine/imgui_te_context.h"
#include "imgui_test_engine/thirdparty/Str/Str.h"

// Warnings
#ifdef _MSC_VER
#pragma warning (disable: 4100) // unreferenced formal parameter
#pragma warning (disable: 4127) // conditional expression is constant
#else
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"
#endif

// Operators
#if IMGUI_VERSION_NUM < 19002
static inline bool operator==(const ImVec2& lhs, const ImVec2& rhs) { return lhs.x == rhs.x && lhs.y == rhs.y; }    // for IM_CHECK_EQ()
static inline bool operator!=(const ImVec2& lhs, const ImVec2& rhs) { return lhs.x != rhs.x || lhs.y != rhs.y; }    // for IM_CHECK_NE()
#endif

//-------------------------------------------------------------------------
// Ideas/Specs for future tests
// It is important we take the habit to write those down.
// - Even if we don't implement the test right away: they allow us to remember edge cases and interesting things to test.
// - Even if they will be hard to actually implement/automate, they still allow us to manually check things.
//-------------------------------------------------------------------------
// TODO: Run test suite with negative coordinates viewports, as it is a frequent code for issues!
// TODO: Tests: Viewport: host A, viewport B over A, make new Modal appears where geometry overlap A -> SHOULD APPEAR OVER B
// TODO: Tests: Viewport: host A, viewport B over A, window C with TopMost, move over host A (may be merged) then drag over B -> SHOULD APPEAR OVER B AKA NOT MERGE IN A, OR, UNMERGE FROM A
//              Actually same test is meaningful even without TopMost flag, since clicking C supposedly should bring it to front, C merged in A and dragging around B should appear over B
//-------------------------------------------------------------------------

//-------------------------------------------------------------------------
// Tests: Viewports
//-------------------------------------------------------------------------

void RegisterTests_Viewports(ImGuiTestEngine* e)
{
#ifdef IMGUI_HAS_VIEWPORT
    ImGuiTest* t = NULL;

    // Require -viewport to register those tests
#if 1 // Set to 0 to verify that a given tests actually fails without viewport enabled
    if ((ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_ViewportsEnable) == 0)
        return;
    if ((ImGui::GetIO().BackendFlags & ImGuiBackendFlags_PlatformHasViewports) == 0)
        return;
    if ((ImGui::GetIO().BackendFlags & ImGuiBackendFlags_RendererHasViewports) == 0)
        return;
#endif

    // ## Basic viewport test
    t = IM_REGISTER_TEST(e, "viewport", "viewport_basic_1");
    //t->Flags |= ImGuiTestFlags_RequireViewports;
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiTestGenericVars& vars = ctx->GenericVars;
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();

        if (vars.Step == 0)
        {
            ImGui::SetNextWindowSize(ImVec2(200, 200));
            ImGui::SetNextWindowPos(main_viewport->WorkPos + ImVec2(20, 20));
        }

        if (vars.Step == 2)
        {
            ImGuiWindow* window = ImGui::FindWindowByName("Test Window");
            if (ctx->UiContext->MovingWindow == window)
                vars.Count++;
            if (vars.Count >= 1)
                return;
        }

        ImGui::Begin("Test Window", NULL, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus); // _NoBringToFrontOnFocus to avoid stray in-between viewport preventing merge. FIXME-TESTS: should test both
        ImGui::Text("hello!");
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ctx->SetRef("Test Window");

        // Inside main viewport
        ImGuiWindow* window = ctx->GetWindowByRef("");
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        ImGuiTestGenericVars& vars = ctx->GenericVars;
        vars.Step = 0;
        ctx->Yield();
        IM_CHECK(window->Viewport == main_viewport);

        // Outside, create its own viewport
        vars.Step = 1;
        ctx->WindowMove("", main_viewport->Pos - ImVec2(20.0f, 20.0f));
        IM_CHECK(window->Viewport != main_viewport);
        IM_CHECK(window->ViewportOwned);
        IM_CHECK(window->Viewport->Window == window);

        // Back inside
        ctx->WindowMove("", main_viewport->WorkPos + ImVec2(20.0f, 20.0f));
        IM_CHECK(window->Viewport == main_viewport);
        IM_CHECK(window->Viewport->Window == NULL);
        IM_CHECK_EQ(window->Pos, main_viewport->WorkPos + ImVec2(20.0f, 20.0f));

        // Test viewport disappearing while moving
        ctx->WindowMove("", main_viewport->Pos - ImVec2(20.0f, 20.0f));
        vars.Step = 2;
        vars.Count = 0;
        ctx->WindowMove("", main_viewport->WorkPos + ImVec2(100.0f, 100.0f));
        IM_CHECK_NE(window->Pos, main_viewport->WorkPos + ImVec2(100.0f, 100.0f));
    };

    // ## Test auto merge (#9568)
#if IMGUI_VERSION_NUM >= 19302
    t = IM_REGISTER_TEST(e, "viewport", "viewport_merge_into_parent");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiWindowClass window_class;
        window_class.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
        ImGui::SetNextWindowClass(&window_class);

        ImGui::SetNextWindowSize({ 500,300 });
        ImGui::Begin("Test Window 1");
        if (ImGui::Button("Open Modal"))
            ImGui::OpenPopup("Test Modal #9568");

        // Center the modal to the parent using a pivot
        ImVec2 parent_pos = ImGui::GetWindowPos();
        ImVec2 parent_size = ImGui::GetWindowSize();
        ImVec2 parent_center = parent_pos + parent_size * 0.5f;

        ImGui::SetNextWindowPos(parent_center, ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(parent_size * 0.80f);
        if (ImGui::BeginPopupModal("Test Modal #9568", NULL, ImGuiWindowFlags_AlwaysAutoResize))
        {
            ImGui::Text("This modal creates a 1-frame rogue OS window glitch on its first frame.");
            if (ImGui::Button("Close"))
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiContext& g = *GImGui;
      
        ImGui::ClearWindowSettings("Test Modal #9568");

        ctx->Yield(2);
        ctx->WindowMove("//Test Window 1", ImGui::GetMainViewport()->Pos + ImVec2(ImGui::GetMainViewport()->Size.x, 50));
        ctx->Yield();

        const int count_a1 = g.ViewportCreatedCount;
        const int count_b1 = g.PlatformWindowsCreatedCount;
        ctx->ItemClick("//Test Window 1/Open Modal");

        const int count_a2 = g.ViewportCreatedCount;
        const int count_b2 = g.PlatformWindowsCreatedCount;
        IM_CHECK_EQ(count_a1, count_a2);
        IM_CHECK_EQ(count_b1, count_b2);
        ctx->ItemClick("//$FOCUSED/Close");

        ctx->ItemClick("//Test Window 1/Open Modal");
        const int count_a3 = g.ViewportCreatedCount;
        const int count_b3 = g.PlatformWindowsCreatedCount;
        IM_CHECK_EQ(count_a1, count_a3);
        IM_CHECK_EQ(count_b1, count_b3);
        ctx->ItemClick("//$FOCUSED/Close");
    };
    t->TeardownFunc = [](ImGuiTestContext* ctx)
    {
        // FIXME: SetNextWindowClass() is never reset :( What is the desirable design?
        ImGuiWindow* window = ctx->GetWindowByRef("//Test Window 1");
        window->WindowClass = ImGuiWindowClass();
    };
#endif

    // ## Test translating cases when hosted by main viewport (or any viewport with ImGuiViewportFlags_CanHostOtherWindows) (#7985)
    t = IM_REGISTER_TEST(e, "viewport", "viewport_translate");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        ImGui::Begin("Test Window 1", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::End();

        ImGui::SetNextWindowViewport(main_viewport->ID);
        ImGui::Begin("Test Window 2", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        const ImVec2 main_viewport_backup_pos = main_viewport->Pos; // Restore is not guaranteed (if test is aborted/fails)

        for (int step = 0; step < 4; step++)
        {
            const bool fully_contained = (step & 1) == 0; // Fully contained or overlapping edge
            const bool locked_to_main_viewport = (step & 2) != 0; // Automatic viewport or locked to main viewport
            ImGuiWindow* window = ctx->GetWindowByRef(locked_to_main_viewport ? "//Test Window 2" : "//Test Window 1");
            ctx->SetRef(window);
            ctx->WindowResize("", { 200, 200 });
            ImVec2 pos1 = { main_viewport->Pos.x + main_viewport->Size.x - (fully_contained ? 250.0f : 150.0f), main_viewport->Pos.y + 20 };
            ctx->WindowMove("", pos1);
            if (fully_contained || locked_to_main_viewport)
                IM_CHECK_EQ(window->Viewport, main_viewport);
            else
                IM_CHECK_NE(window->Viewport, main_viewport);
            IM_CHECK_EQ(window->Pos, pos1);
            ctx->ViewportPlatform_SetWindowPos(main_viewport, main_viewport->Pos - ImVec2(30.0f, 0.0f));
            ImVec2 pos2 = { main_viewport->Pos.x + main_viewport->Size.x - (fully_contained ? 250.0f : 150.0f), main_viewport->Pos.y + 20 };
#if IMGUI_VERSION_NUM < 19114
            if (!fully_contained && locked_to_main_viewport) // Fixed by #7985
                continue;
#endif
            if (fully_contained || locked_to_main_viewport)
            {
                IM_CHECK_EQ(window->Viewport, main_viewport);
                IM_CHECK_EQ(window->Pos, pos2);
            }
            else
            {
                IM_CHECK_NE(window->Viewport, main_viewport);
                IM_CHECK_EQ(window->Pos, pos1);
            }
            ctx->ViewportPlatform_SetWindowPos(main_viewport, main_viewport_backup_pos);
        }
    };

    // ## Test value of ParentViewportID (include bug #4756)
    t = IM_REGISTER_TEST(e, "viewport", "viewport_parent_id");
    struct DefaultParentIdVars { ImGuiWindowClass WindowClass; bool SetWindowClass = false; };
    t->SetVarsDataType<DefaultParentIdVars>();
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        DefaultParentIdVars& vars = ctx->GetVars<DefaultParentIdVars>();
        if (vars.SetWindowClass)
            ImGui::SetNextWindowClass(&vars.WindowClass);
        ImGui::SetNextWindowSize(ImVec2(50, 50));
        ImGui::Begin("Test Window with Class", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiContext& g = *ctx->UiContext;
        DefaultParentIdVars& vars = ctx->GetVars<DefaultParentIdVars>();
        ctx->SetRef("Test Window with Class");
        ImGuiWindow* window = ctx->GetWindowByRef("");

        // Reset class at it currently persist if not set
        vars.WindowClass = ImGuiWindowClass();
        vars.SetWindowClass = true;
        ctx->Yield();

        // Default value.
        ctx->WindowMove("", ImGui::GetMainViewport()->Pos + ImVec2(100, 100));
        IM_CHECK_EQ(window->ViewportOwned, false);
        IM_CHECK_EQ(window->WindowClass.ParentViewportId, (ImGuiID)-1);  // Default value

        // Unset. Result depends on ConfigViewportsNoDefaultParent value.
        vars.WindowClass.ViewportFlagsOverrideSet = ImGuiViewportFlags_NoAutoMerge;
        vars.SetWindowClass = true;

        g.IO.ConfigViewportsNoDefaultParent = true;
        ctx->Yield();
        IM_CHECK_EQ(window->Viewport->ParentViewportId, (ImGuiID)0);

        g.IO.ConfigViewportsNoDefaultParent = false;
        ctx->Yield();
        const ImGuiID IMGUI_VIEWPORT_DEFAULT_ID = ImGui::GetMainViewport()->ID;
        IM_CHECK_EQ(window->Viewport->ParentViewportId, IMGUI_VIEWPORT_DEFAULT_ID);

        // Explicitly set parent viewport id. 0 may or may not be a special value. Currently it isn't.
        vars.WindowClass.ParentViewportId = 0;
        ctx->Yield();
        IM_CHECK_EQ(window->Viewport->ParentViewportId, (ImGuiID)0);

        // This is definitely a non-special value.
        vars.WindowClass.ParentViewportId = 0x12345678;
        ctx->Yield();
        IM_CHECK_EQ(window->Viewport->ParentViewportId, (ImGuiID)0x12345678);
    };

    // Test Platform Focus leading to Dear ImGui focus (#6299)
    t = IM_REGISTER_TEST(e, "viewport", "viewport_platform_focus");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->Pos + ImVec2(10, 10));
        ImGui::SetNextWindowSize(ImVec2(200, 200)); // Assume fitting in host viewport
        ImGui::Begin("Window A", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::Button("Button A");
        ImGui::BeginChild("Child A", ImVec2(100, 100), ImGuiChildFlags_Borders);
        ImGui::Button("Button Child A");
        ImGui::EndChild();
        ImGui::End();

        ImGui::SetNextWindowPos(ImGui::GetMainViewport()->Pos + ImVec2(ImGui::GetMainViewport()->Size.x, 10));
        ImGui::Begin("Window B", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::Button("Button B");
        ImGui::BeginChild("Child B", ImVec2(100, 100), ImGuiChildFlags_Borders);
        ImGui::Button("Button Child B");
        ImGui::EndChild();
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiContext& g = *ctx->UiContext;
        ImGuiWindow* window_a = ctx->WindowInfo("//Window A").Window;
        ImGuiWindow* window_b = ctx->WindowInfo("//Window B").Window;
        ImGuiWindow* window_child_a = ctx->WindowInfo("//Window A/Child A").Window;
        ImGuiWindow* window_child_b = ctx->WindowInfo("//Window B/Child B").Window;
        IM_CHECK_SILENT(window_a && window_b && window_child_a && window_child_b);
        ctx->Yield();

        ImGuiViewportP* viewport_a = window_a->Viewport;
        ImGuiViewportP* viewport_b = window_b->Viewport; IM_UNUSED(viewport_b);
        IM_CHECK(window_a->Viewport != NULL);
        IM_CHECK(window_a->ViewportId == ImGui::GetMainViewport()->ID);
        IM_CHECK(window_b->Viewport != NULL);
        IM_CHECK(window_b->ViewportId != ImGui::GetMainViewport()->ID);

        ctx->ItemClick("//Window A/Button A");
        IM_CHECK_EQ(g.NavWindow, window_a);
        ctx->ViewportPlatform_SetWindowFocus(viewport_a);   // No-op
        IM_CHECK_EQ(g.NavWindow, window_a);

#if IMGUI_VERSION_NUM >= 18948
        ctx->ViewportPlatform_SetWindowFocus(viewport_b);
        IM_CHECK_EQ(g.NavWindow, window_b);

        ctx->ViewportPlatform_SetWindowFocus(viewport_a);
        IM_CHECK_EQ(g.NavWindow, window_a);
        ctx->SetRef(window_child_a);
        ctx->ItemClick("Button Child A");
        IM_CHECK_EQ(g.NavWindow, window_child_a);
        ctx->ViewportPlatform_SetWindowFocus(viewport_b);
        IM_CHECK_EQ(g.NavWindow, window_b);
        ctx->ViewportPlatform_SetWindowFocus(viewport_a);
        IM_CHECK_EQ(g.NavWindow, window_child_a);

        ctx->ViewportPlatform_SetWindowFocus(viewport_b);
        ctx->SetRef(window_child_b);
        ctx->ItemClick("Button Child B");
        IM_CHECK_EQ(g.NavWindow, window_child_b);
        ctx->ViewportPlatform_SetWindowFocus(viewport_a);
        IM_CHECK_EQ(g.NavWindow, window_child_a);
        ctx->ViewportPlatform_SetWindowFocus(viewport_b);
        IM_CHECK_EQ(g.NavWindow, window_child_b);

        ctx->MouseClickOnVoid(ImGuiMouseButton_Left, viewport_a);
        IM_CHECK(g.NavWindow == NULL);

        // Verify that TestEngine mouse actions are propagated to focus.
        IM_CHECK((viewport_a->Flags & ImGuiViewportFlags_IsFocused) != 0);
        IM_CHECK((viewport_b->Flags & ImGuiViewportFlags_IsFocused) == 0);
        IM_CHECK_GT(viewport_a->LastFocusedStampCount, viewport_b->LastFocusedStampCount);

        // Verify that NULL focus is preserved after refocusing Viewport A which didn't have focus.
        ctx->SetRef("");
        ctx->ItemClick("//Window B/Button B");
        IM_CHECK((viewport_b->Flags & ImGuiViewportFlags_IsFocused) != 0);
        IM_CHECK_EQ(g.NavWindow, window_b);
        ctx->ViewportPlatform_SetWindowFocus(viewport_a);
        IM_CHECK(g.NavWindow == NULL);
#endif
    };

    // More tests Platform Focus leading to Dear ImGui focus (#6299)
#if IMGUI_VERSION_NUM >= 18956
    t = IM_REGISTER_TEST(e, "viewport", "viewport_platform_focus_2");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        ImGui::Begin("Window A", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::Button("Button A");
        ImGui::End();

        ImGui::Begin("Window B", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::Button("Button B");
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiContext& g = *ctx->UiContext;
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        ImGuiWindow* window_a = ctx->WindowInfo("//Window A").Window;
        ImGuiWindow* window_b = ctx->WindowInfo("//Window B").Window;

        // Move all other windows which could be occluding to main viewport
        // FIXME-TESTS: Could add dedicated/shared helpers?
        for (ImGuiWindow* window : g.WindowsFocusOrder)
            if (window != window_a && window != window_b && window->Viewport != main_viewport && window->WasActive)
            {
                ctx->WindowResize(window->ID, ImVec2(100, 100));
                ctx->WindowMove(window->ID, main_viewport->Pos + ImVec2(10, 10));
                IM_CHECK(window->Viewport == main_viewport);
            }

        ctx->WindowResize("//Window A", ImVec2(100, 100));
        ctx->WindowMove("//Window A", main_viewport->Pos + ImVec2(10,10));
        IM_CHECK(window_a->Viewport == main_viewport);

        ctx->WindowResize("//Window B", ImVec2(100, 100));
        ctx->WindowMove("//Window B", main_viewport->Pos + ImVec2(30, 30));
        IM_CHECK(window_b->Viewport == main_viewport);

        ctx->WindowMove("//Window B", main_viewport->Pos + ImVec2(main_viewport->Size.x, 0.0f));
        IM_CHECK(window_b->Viewport != main_viewport);
        IM_CHECK(g.NavWindow == window_b);

        ctx->WindowMove("//Window B", main_viewport->Pos + ImVec2(30, 30));
        IM_CHECK(window_b->Viewport == main_viewport);
        IM_CHECK(g.NavWindow == window_b);
    };
#endif

    // More tests Platform Focus leading to Dear ImGui focus (#6462)
    // Test closing a popup in viewport and opening another one also in viewport, temporary focus of parent viewport should not interfere.
#if IMGUI_VERSION_NUM >= 18958
    t = IM_REGISTER_TEST(e, "viewport", "viewport_platform_focus_3");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        if (ImGui::Begin("Test Window", NULL, ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize)) // will make small
        {
            if (ImGui::BeginPopup("second"))
            {
                ImGui::Text("success message!");
                ImGui::EndPopup();
            }

            bool open_second_popup = false;
            if (ImGui::BeginPopup("first"))
            {
                if (ImGui::Button("open second popup"))
                    open_second_popup = true;
                ImGui::EndPopup();
            }
            if (open_second_popup)
                ImGui::OpenPopup("second");

            if (ImGui::Button("open first popup"))
                ImGui::OpenPopup("first");
        }
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        ImGuiWindow* window = ctx->WindowInfo("//Test Window").Window;
        IM_CHECK(window != NULL);
        ctx->WindowMove(window->ID, main_viewport->Pos + ImVec2(main_viewport->Size.x - window->Size.x - 2.0f, 10.0f));
        IM_CHECK(window->Viewport == main_viewport);

        ctx->ItemClick("//Test Window/open first popup");
        ImGuiWindow* popup_1 = ctx->WindowInfo("//$FOCUSED").Window;
        IM_CHECK(popup_1 && (popup_1->Flags & ImGuiWindowFlags_Popup));
        IM_CHECK(popup_1->Viewport != main_viewport);

        // Important: as per https://github.com/ocornut/imgui/issues/6462, prior to our fix this depends on backend handling
        // the ImGuiViewportFlags_NoFocusOnClick flag or not. Behavior may be different depending on backend (e.g. mock viewport support vs interactive win32/glfw backend).
        ctx->ItemClick("//$FOCUSED/open second popup");
        ImGuiWindow* popup_2 = ctx->WindowInfo("//$FOCUSED").Window;
        IM_CHECK(popup_2 && (popup_2->Flags & ImGuiWindowFlags_Popup));
        IM_CHECK(popup_2 != popup_1);
        IM_CHECK(popup_2->Viewport != main_viewport);
    };
#endif

    // More tests Platform Focus leading to Dear ImGui focus (#6462)
    // Test a docking-related edge case that used to crash.
    // - Dock node created by NewFrame are not in same hierarchy as implicit DebugWindow (no ParentInBeginStack link)
    // - Made FindBlockingModal() crash it won't find any match exploring ParentInBeginStack chain.
#if IMGUI_VERSION_NUM >= 18963
    t = IM_REGISTER_TEST(e, "viewport", "viewport_platform_focus_4");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        if (ImGui::Begin("Test Window 1", NULL, ImGuiWindowFlags_NoSavedSettings))
        {
            if (ImGui::Button("Open modal"))
                ImGui::OpenPopup("Modal");

            if (ImGui::BeginPopupModal("Modal"))
            {
                if (ImGui::Button("Close"))
                    ImGui::CloseCurrentPopup();
                ImGui::EndPopup();
            }
        }
        ImGui::End();
        ImGui::Begin("Sibling", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::End();

        ImGui::Begin("Test Window 2", NULL, ImGuiWindowFlags_NoSavedSettings);
        ImGui::End();
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();

        // Dock and move to ensure the dock node has its own viewport
        ctx->DockClear("Test Window 1", "Sibling", "Test Window 2", NULL);
        ImGuiWindow* window_1 = ctx->WindowInfo("//Test Window 1").Window;
        IM_CHECK(window_1 != NULL);
        ctx->WindowMove(window_1->ID, main_viewport->Pos + ImVec2(main_viewport->Size.x, 0.0f));
        IM_CHECK(window_1->Viewport != main_viewport);
        ctx->DockInto("Sibling", "Test Window 1");

        ImGuiWindow* window_2 = ctx->WindowInfo("//Test Window 2").Window;
        IM_CHECK(window_2 != NULL);
        ctx->WindowMove(window_2->ID, window_1->Rect().GetBL() + ImVec2(0.0f, 10.0f));
        IM_CHECK(window_2->Viewport != main_viewport);
        IM_CHECK(window_2->Viewport != window_1->Viewport);

        //ctx->WindowFocus("//Test Window 1");
        ctx->ItemClick("//Test Window 1/Open modal");

        ImGuiWindow* window_modal = ctx->WindowInfo("//$FOCUSED").Window;
        IM_CHECK(window_modal != NULL);
        ctx->WindowMove(window_modal->ID, window_2->Rect().GetBL() + ImVec2(0.0f, 10.0f));

        ctx->ViewportPlatform_SetWindowFocus(window_2->Viewport); // Used to crash in FindBlockingModal()
    };
#endif

    // Test Platform Close behaviors
    t = IM_REGISTER_TEST(e, "viewport", "viewport_platform_close");
    auto GenericGuiFuncTwoWindows = [](ImGuiTestContext* ctx)
    {
        auto& vars = ctx->GenericVars;
        if (ctx->IsFirstGuiFrame())
            vars.ShowWindow1 = vars.ShowWindow2 = true;
        if (ctx->IsGuiFuncOnly())
        {
            ImGui::Begin("Gui Func Configuration");
            ImGui::Checkbox("ShowWindow1", &vars.ShowWindow1);
            ImGui::Checkbox("ShowWindow2", &vars.ShowWindow2);
            ImGui::End();
        }

        if (vars.ShowWindow1)
        {
            ImGui::Begin("Window 1", &vars.ShowWindow1, ImGuiWindowFlags_NoSavedSettings);
            ImGui::ColorButton("dummy", ImVec4(1.0f, 0.5f, 0.5f, 1.0f), ImGuiColorEditFlags_NoTooltip, ImVec2(250, 250));
            ImGui::End();
        }
        if (vars.ShowWindow2)
        {
            ImGui::Begin("Window 2", &vars.ShowWindow2, ImGuiWindowFlags_NoSavedSettings);
            ImGui::ColorButton("dummy", ImVec4(1.0f, 0.5f, 0.5f, 1.0f), ImGuiColorEditFlags_NoTooltip, ImVec2(250, 250));
            ImGui::End();
        }
    };
    t->GuiFunc = GenericGuiFuncTwoWindows;
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        //ImGuiContext& g = *ctx->UiContext;
        //g.IO.ConfigViewportsNoDecoration = false; // Not even necessary since Closure can happens without decorations.
        //ctx->Yield(3);

        auto& vars = ctx->GenericVars;

        ctx->DockClear("Window 1", "Window 2", NULL);
        ctx->WindowMove("Window 1", ImGui::GetMainViewport()->Pos + ImVec2(ImGui::GetMainViewport()->Size.x, 0.0f));
        ctx->DockInto("Window 2", "Window 1");
        IM_CHECK_EQ(vars.ShowWindow1, true);
        IM_CHECK_EQ(vars.ShowWindow2, true);

        ImGuiWindow* window_1 = ctx->GetWindowByRef("Window 1");
        ctx->WindowFocus("Window 1");
        ctx->ViewportPlatform_CloseWindow(window_1->Viewport);
        //ctx->Yield(2);

        IM_CHECK_EQ(vars.ShowWindow1, false);
#if IMGUI_VERSION_NUM >= 18964
        IM_CHECK_EQ(vars.ShowWindow2, false);
#else
        IM_CHECK_EQ(vars.ShowWindow2, true);  // Old behavior
#endif
    };

    // ## Test Platform Close behavior on nested windows/dockspaces (#8887)
    t = IM_REGISTER_TEST(e, "viewport", "viewport_platform_close_2");
    struct PlatformCloseVars { bool ParentIsOpen = true; bool ChildsIsOpen[3] = { true, true, true }; };
    t->SetVarsDataType<PlatformCloseVars>();
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        auto& vars = ctx->GetVars<PlatformCloseVars>();
        ImGui::Begin("Test Window", NULL, ImGuiWindowFlags_NoSavedSettings);
        if (ImGui::Button("Reopen Parent"))
            vars.ParentIsOpen = true;
        if (ImGui::Button("Reopen All"))
            vars.ParentIsOpen = vars.ChildsIsOpen[0] = vars.ChildsIsOpen[1] = vars.ChildsIsOpen[2] = true;
        ImGui::End();

        ImGui::SetNextWindowSize({ 800.f, 1000.f }, ImGuiCond_FirstUseEver);
        if (vars.ParentIsOpen)
        {
            ImGui::Begin("Parent Window", &vars.ParentIsOpen, ImGuiWindowFlags_NoSavedSettings);
            ImGuiID dockspace_id = ImGui::GetID("dockspace");
            ImGui::DockSpace(dockspace_id, ImVec2(500, 500));
            for (int i = 0; i < 3; ++i)
                if (vars.ChildsIsOpen[i])
                {
                    ImGui::SetNextWindowDockID(dockspace_id, ImGuiCond_Always);
                    ImGui::Begin(Str30f("Docked Window %d", i).c_str(), &vars.ChildsIsOpen[i], ImGuiWindowFlags_NoSavedSettings);
                    ImGui::End();
                }
            ImGui::End();
        }
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        auto& vars = ctx->GetVars<PlatformCloseVars>();
        ctx->ItemClick("//Test Window//Reopen All");
        IM_CHECK(vars.ParentIsOpen && vars.ChildsIsOpen[0] && vars.ChildsIsOpen[1] && vars.ChildsIsOpen[2]);

        // Ensure in a standalone viewport
        // FIXME: A helper would be nice for this.
        ctx->DockClear("Parent Window", NULL);
        ctx->WindowMove("Parent Window", ImGui::GetMainViewport()->Pos + ImVec2(ImGui::GetMainViewport()->Size.x, 0.0f));
        ImGuiWindow* window = ctx->GetWindowByRef("Parent Window");
        IM_CHECK(window->Viewport != ImGui::GetMainViewport());

        // Close using Platform decoration
        ctx->ViewportPlatform_CloseWindow(window->Viewport);
        IM_CHECK_EQ(vars.ParentIsOpen, false);
#if IMGUI_VERSION_NUM >= 19223
        IM_CHECK_EQ(vars.ChildsIsOpen[0], true);
        IM_CHECK_EQ(vars.ChildsIsOpen[1], true);
        IM_CHECK_EQ(vars.ChildsIsOpen[2], true);
#endif

        ctx->ItemClick("//Test Window//Reopen All");
        ctx->WindowClose("Parent Window");
        IM_CHECK_EQ(vars.ParentIsOpen, false);
        IM_CHECK_EQ(vars.ChildsIsOpen[0], true);
        IM_CHECK_EQ(vars.ChildsIsOpen[1], true);
        IM_CHECK_EQ(vars.ChildsIsOpen[2], true);
    };

#if IMGUI_VERSION_NUM >= 18965
    // ## Test transfer/reuse of viewport when changing owner window, generally due to docking changes, e.g. "Window 1" add itself to a docking TabBar
    // ## With some backends + without OS decoration, viewport destroy/recreate can be so seamless they are not always noticeable.
    // ## Usually once OS decoration are visible it gets obvious when that happens.
    // Case 1:
    // - Config: [X] NoAutoMerge
    // - Floating Window 1 in own viewport.
    // - Toggle AlwaysTabBar -> ensure no viewport recreation or flickering.
    t = IM_REGISTER_TEST(e, "viewport", "viewport_owner_change_1");
    t->GuiFunc = GenericGuiFuncTwoWindows;
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiContext& g = *ctx->UiContext;
        auto& vars = ctx->GenericVars;
        vars.ShowWindow2 = false;
        ctx->DockClear("Window 1", NULL);
        g.IO.ConfigViewportsNoAutoMerge = false;
        g.IO.ConfigDockingAlwaysTabBar = false;
        ctx->Yield(2);

        for (int variant = 0; variant < 2; variant++)
        {
            g.IO.ConfigViewportsNoAutoMerge = (variant == 1);
            ctx->LogInfo("VARIANT %d", variant);
            ctx->LogInfo("- io.ConfigViewportsNoAutoMerge = %d", g.IO.ConfigViewportsNoAutoMerge);
            ctx->LogInfo("- io.ConfigDockingAlwaysTabBar = %d", g.IO.ConfigDockingAlwaysTabBar);

            ImGuiWindow* window_1 = ctx->GetWindowByRef("Window 1");
            ctx->DockClear("Window 1", NULL);
            ctx->WindowMove("Window 1", ImGui::GetMainViewport()->Pos + ImVec2(ImGui::GetMainViewport()->Size.x, 0.0f));
            IM_CHECK(window_1->RootWindowDockTree->ViewportOwned);

            {
                const int prev_viewport_created_count = g.ViewportCreatedCount;
                g.IO.ConfigDockingAlwaysTabBar = true;
                ctx->Yield(3);
                IM_CHECK_EQ(prev_viewport_created_count, g.ViewportCreatedCount);
            }
            {
                const int prev_viewport_created_count = g.ViewportCreatedCount;
                g.IO.ConfigDockingAlwaysTabBar = false;
                ctx->Yield(3);
                IM_CHECK_EQ(prev_viewport_created_count, g.ViewportCreatedCount);
            }
        }
    };

    // ## Test transfer/reuse of viewport when changing owner window, generally due to docking changes, e.g. "Window 1" add itself to a docking TabBar
    // Case 2:
    // - Window 1 and Window 2 docked together, floating in their own viewport.
    // - Toggling visibility of Window 2.
    t = IM_REGISTER_TEST(e, "viewport", "viewport_owner_change_2");
    t->GuiFunc = GenericGuiFuncTwoWindows;
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ImGuiContext& g = *ctx->UiContext;
        auto& vars = ctx->GenericVars;
        g.IO.ConfigViewportsNoAutoMerge = false;
        g.IO.ConfigDockingAlwaysTabBar = false;
        ctx->Yield(2);
        ctx->DockClear("Window 1", "Window 2", NULL);

        for (int variant = 0; variant < 8; variant++)
        {
            g.IO.ConfigDockingAlwaysTabBar = (variant & 1) != 0;
            g.IO.ConfigViewportsNoAutoMerge = (variant & 2) != 0;
            bool close_window_1 = (variant & 4) != 0;
            ctx->LogInfo("VARIANT %d", variant);
            ctx->LogInfo("- io.ConfigDockingAlwaysTabBar = %d", g.IO.ConfigDockingAlwaysTabBar);
            ctx->LogInfo("- io.ConfigViewportsNoAutoMerge = %d", g.IO.ConfigViewportsNoAutoMerge);
            ctx->LogInfo("- close %s", close_window_1 ? "'Window 1'" : "'Window 2'");

            ImGuiWindow* window_1 = ctx->GetWindowByRef("Window 1");
            //ImGuiWindow* window_2 = ctx->GetWindowByRef("Window 1");
            ctx->WindowMove("Window 1", ImGui::GetMainViewport()->Pos + ImVec2(ImGui::GetMainViewport()->Size.x, 0.0f));

            ctx->WindowResize("Window 1", ImVec2(255, 255));
            ctx->WindowResize("Window 2", ImVec2(255, 255));

            ctx->DockInto("Window 2", "Window 1");
            IM_CHECK(window_1->RootWindowDockTree->ViewportOwned);

            // Variant flag 4: try both order

            // FIXME-TESTS: Ideally we'd compare g.ViewportsCreatedCount and not g.PlatformWindowsCreatedCount
            // But we still have some spots where a viewports gets created then removed.

            // Close window
            {
                const int prev_count = g.PlatformWindowsCreatedCount;
                if ((variant & 4) == 0)
                    ctx->WindowClose("Window 2");
                else
                    ctx->WindowClose("Window 1");
                ctx->Yield(3);
                IM_CHECK_EQ(prev_count, g.PlatformWindowsCreatedCount);
            }

            // Reappear
            {
                const int prev_count = g.PlatformWindowsCreatedCount;
                if ((variant & 4) == 0)
                    vars.ShowWindow2 = true;
                else
                    vars.ShowWindow1 = true;
                ctx->Yield(3);
                IM_CHECK_EQ(prev_count, g.PlatformWindowsCreatedCount);
            }

            // Dock
            {
                const int prev_count = g.PlatformWindowsCreatedCount;
                if ((variant & 4) == 0)
                    ctx->DockInto("Window 2", "Window 1", ImGuiDir_Down);
                else
                    ctx->DockInto("Window 1", "Window 2", ImGuiDir_Down);
                ctx->Yield(3);
                IM_CHECK_EQ(prev_count + 1, g.PlatformWindowsCreatedCount);
            }
        }
    };
#endif

#if IMGUI_VERSION_NUM >= 19303
    // Repro for #9631
    t = IM_REGISTER_TEST(e, "viewport", "viewport_owner_change_3");
    t->GuiFunc = GenericGuiFuncTwoWindows;
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        auto& vars = ctx->GenericVars;
        vars.ShowWindow1 = true;
        vars.ShowWindow2 = true;
        ctx->DockClear("Window 1", "Window 2", nullptr);
        ctx->WindowResize("Window 1", { 800,400 });
        ctx->WindowResize("Window 2", { 800,400 });
        ctx->DockInto("Window 2", "Window 1", ImGuiDir_Right);
        ImGuiWindow* window_1 = ctx->GetWindowByRef("Window 1");
        ImGuiWindow* window_2 = ctx->GetWindowByRef("Window 2");
        IM_CHECK(window_1->DockNode != NULL);
        ImGuiViewportP* main_viewport = (ImGuiViewportP*)ImGui::GetMainViewport();
        // FIXME-TESTS: Unclear way to move a root split dock node.
#if 0
        //ImVec2 p = main_viewport->Pos + ImVec2(main_viewport->Size.x - 50 - window_1->Size.x, 50.0f);
        //ctx->WindowMove(window_1->DockNode->HostWindow->ID, p);
#else
        ctx->MouseSetViewport(window_1);
        ctx->MouseMoveToPos(window_1->Rect().GetTR() + ImVec2(-30, +30));
        ctx->MouseDown();
        ctx->MouseMoveToPos(main_viewport->Pos + ImVec2(main_viewport->Size.x - 50, 50.0f));
        ctx->MouseUp();
#endif
        IM_CHECK(window_1->Viewport != main_viewport);
        IM_CHECK(window_2->Viewport != main_viewport);
        IM_CHECK(main_viewport->GetMainRect().Contains(window_1->Rect()) == true);
        IM_CHECK(main_viewport->GetMainRect().Contains(window_2->Rect()) == false);
        ctx->Yield(2);
        ctx->WindowClose("Window 1"); // somehow vars.ShowWindow1 doesn't repro the same way (viewport focus related?)
        ctx->Yield(2);
        ctx->WindowClose("Window 2"); // "
        ctx->Yield(2);
        vars.ShowWindow1 = true;
        ctx->Yield(2);
        IM_CHECK(window_1->Viewport != main_viewport); // Inherit full size
    };
#endif

#if IMGUI_VERSION_NUM >= 19312
    // Undocking a single-window node doesn't leave parent viewport stuck with _NoInputs. (#9659)
    t = IM_REGISTER_TEST(e, "viewport", "viewport_owner_change_4");
    t->GuiFunc = [](ImGuiTestContext* ctx)
    {
        const char* names[] = { "Window 1", "Window 2", "Window 3" };
        for (const char* name : names)
        {
            ImGui::SetNextWindowSize(ImVec2(300, 300), ImGuiCond_FirstUseEver);
            ImGui::Begin(name, NULL, ImGuiWindowFlags_NoSavedSettings);
            ImGui::Button("Button");
            ImGui::End();
        }
    };
    t->TestFunc = [](ImGuiTestContext* ctx)
    {
        ctx->DockClear("Window 1", "Window 2", "Window 3", NULL);
        ImGuiViewport* main_viewport = ImGui::GetMainViewport();
        ctx->WindowMove("Window 1", main_viewport->Pos + ImVec2(main_viewport->Size.x, 0.0f));
        ctx->DockInto("Window 2", "Window 1", ImGuiDir_Down);
        ctx->DockInto("Window 3", "Window 2", ImGuiDir_Right);
        ImGuiWindow* window_1 = ctx->GetWindowByRef("Window 1");
        ImGuiWindow* window_3 = ctx->GetWindowByRef("Window 3");
        ImGuiViewport* viewport = window_1->Viewport;
        IM_CHECK(viewport != main_viewport && viewport == window_3->Viewport);
        IM_CHECK(window_1->DockNode != NULL);
        ctx->UndockNode(window_1->DockNode->ID);
        IM_CHECK(ctx->WindowIsUndockedOrStandalone(window_1));
        IM_CHECK(window_1->Viewport != viewport);
        IM_CHECK(window_3->Viewport == viewport);
        IM_CHECK((viewport->Flags & ImGuiViewportFlags_NoInputs) == 0);
        ctx->ItemClick("//Window 3/Button");
    };
#endif

#else
    IM_UNUSED(e);
#endif
}
