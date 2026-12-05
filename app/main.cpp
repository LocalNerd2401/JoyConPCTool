// Joy Con HUB - entry point. SDL3 is used only for the window and renderer.
#include "HubUI.h"
#include "Reporter.h"
#include "Updater.h"

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <string>

static int Fail(const char* What, const char* Reason)
{
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, What, Reason, nullptr);
	return 1;
}

int main(int, char**)
{
	Reporter Report; // first, so it also records the rest starting and closing
	JoyConCore::Manager Manager;
	std::string Error;
	if (!Manager.Initialize(&Error))
	{
		return Fail("JoyConCore failed to start", Error.c_str());
	}

	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		return Fail("SDL_Init failed", SDL_GetError());
	}

	const float MainScale = SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay());
	SDL_Window* Window = SDL_CreateWindow("Joy Con HUB",
		static_cast<int>(1360 * MainScale), static_cast<int>(860 * MainScale),
		SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN | SDL_WINDOW_HIGH_PIXEL_DENSITY);
	if (!Window)
	{
		return Fail("SDL_CreateWindow failed", SDL_GetError());
	}
	SDL_Renderer* Renderer = SDL_CreateRenderer(Window, nullptr);
	if (!Renderer)
	{
		return Fail("SDL_CreateRenderer failed", SDL_GetError());
	}
	SDL_SetRenderVSync(Renderer, 1);
	SDL_SetWindowPosition(Window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
	SDL_ShowWindow(Window);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& IO = ImGui::GetIO();
	IO.IniFilename = nullptr;
	ImGui::StyleColorsDark();
	ImGuiStyle& Style = ImGui::GetStyle();
	Style.FrameRounding = 4.f;
	Style.GrabRounding = 4.f;
	Style.ScaleAllSizes(MainScale);
	Style.FontScaleDpi = MainScale;

	ImGui_ImplSDL3_InitForSDLRenderer(Window, Renderer);
	ImGui_ImplSDLRenderer3_Init(Renderer);

	HubUI UI(Manager, Report);
	Updater Update;

	Uint64 LastTicks = SDL_GetTicksNS();
	bool bDone = false;
	while (!bDone)
	{
		SDL_Event Event;
		while (SDL_PollEvent(&Event))
		{
			ImGui_ImplSDL3_ProcessEvent(&Event);
			if (Event.type == SDL_EVENT_QUIT)
			{
				bDone = true;
			}
			if (Event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED && Event.window.windowID == SDL_GetWindowID(Window))
			{
				bDone = true;
			}
		}

		const Uint64 Now = SDL_GetTicksNS();
		const float DeltaSeconds = static_cast<float>(Now - LastTicks) / 1e9f;
		LastTicks = Now;

		Manager.SetSearchWhileConnected(Report.SearchWhileConnected());
		Report.Update(Manager.GetDevices());

		if (SDL_GetWindowFlags(Window) & SDL_WINDOW_MINIMIZED)
		{
			Manager.Update(); // keep discovering / pruning while minimized
			SDL_Delay(10);
			continue;
		}

		ImGui_ImplSDLRenderer3_NewFrame();
		ImGui_ImplSDL3_NewFrame();
		ImGui::NewFrame();

		UI.Draw(DeltaSeconds);
		Update.Draw();
		Report.Draw();
		bDone |= Update.WantsRestart();

		ImGui::Render();
		SDL_SetRenderScale(Renderer, IO.DisplayFramebufferScale.x, IO.DisplayFramebufferScale.y);
		SDL_SetRenderDrawColorFloat(Renderer, 0.08f, 0.08f, 0.1f, 1.f);
		SDL_RenderClear(Renderer);
		ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), Renderer);
		SDL_RenderPresent(Renderer);
	}

	// Silences rumble and closes every controller before the window goes away.
	Manager.Shutdown();
	if (Update.WantsRestart())
	{
		Update.Restart();
	}

	ImGui_ImplSDLRenderer3_Shutdown();
	ImGui_ImplSDL3_Shutdown();
	ImGui::DestroyContext();
	SDL_DestroyRenderer(Renderer);
	SDL_DestroyWindow(Window);
	SDL_Quit();
	return 0;
}
