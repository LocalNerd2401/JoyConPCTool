#include "JoyConKeys.h"

#define LOCTEXT_NAMESPACE "JoyConInput"

namespace JoyConKeys
{
	const FJoyConHandKeys Hands[2] = {
		{
			"JoyConL_PointerX", "JoyConL_PointerY", "JoyConL_Pointer",
			"JoyConL_GyroX", "JoyConL_GyroY", "JoyConL_Gyro",
			"JoyConL_TiltX", "JoyConL_TiltY", "JoyConL_Tilt",
			"JoyConL_MouseX", "JoyConL_MouseY", "JoyConL_Mouse",
			"JoyConL_Shake", "JoyConL_SL", "JoyConL_SR",
		},
		{
			"JoyConR_PointerX", "JoyConR_PointerY", "JoyConR_Pointer",
			"JoyConR_GyroX", "JoyConR_GyroY", "JoyConR_Gyro",
			"JoyConR_TiltX", "JoyConR_TiltY", "JoyConR_Tilt",
			"JoyConR_MouseX", "JoyConR_MouseY", "JoyConR_Mouse",
			"JoyConR_Shake", "JoyConR_SL", "JoyConR_SR",
		},
	};
	const FKey Home("JoyCon_Home");
	const FKey Capture("JoyCon_Capture");
	const FKey C("JoyCon_C");
	const FKey GL("JoyCon_GL");
	const FKey GR("JoyCon_GR");

	void Register()
	{
		if (Home.IsValid())
		{
			return; // the plugin was reloaded
		}

		const FName Category("JoyCon");
		EKeys::AddMenuCategoryDisplayInfo(Category, LOCTEXT("Category", "Joy-Con"), "GraphEditor.PadEvent_16x");

		auto AddButton = [&](const FKey& Key, const FText& Name)
		{
			EKeys::AddKey(FKeyDetails(Key, Name, FKeyDetails::GamepadKey, Category));
		};
		auto AddAxis = [&](const FKey& X, const FKey& Y, const FKey& Both, const FText& Name)
		{
			const uint32 Flags = FKeyDetails::GamepadKey | FKeyDetails::Axis1D;
			EKeys::AddKey(FKeyDetails(X, FText::Format(LOCTEXT("AxisX", "{0} X"), Name), Flags, Category));
			EKeys::AddKey(FKeyDetails(Y, FText::Format(LOCTEXT("AxisY", "{0} Y"), Name), Flags, Category));
			EKeys::AddPairedKey(FKeyDetails(Both, FText::Format(LOCTEXT("Axis2D", "{0} 2D-Axis"), Name),
				FKeyDetails::GamepadKey | FKeyDetails::Axis2D, Category), X, Y);
		};

		const FText HandNames[2] = { LOCTEXT("Left", "Joy-Con (L)"), LOCTEXT("Right", "Joy-Con (R)") };
		for (int32 Hand = 0; Hand < 2; ++Hand)
		{
			const FJoyConHandKeys& Keys = Hands[Hand];
			const FText& Name = HandNames[Hand];
			AddAxis(Keys.PointerX, Keys.PointerY, Keys.Pointer, FText::Format(LOCTEXT("Pointer", "{0} Pointer"), Name));
			AddAxis(Keys.GyroX, Keys.GyroY, Keys.Gyro, FText::Format(LOCTEXT("Gyro", "{0} Gyro"), Name));
			AddAxis(Keys.TiltX, Keys.TiltY, Keys.Tilt, FText::Format(LOCTEXT("Tilt", "{0} Tilt"), Name));
			AddAxis(Keys.MouseX, Keys.MouseY, Keys.Mouse, FText::Format(LOCTEXT("Mouse", "{0} Mouse"), Name));
			AddButton(Keys.Shake, FText::Format(LOCTEXT("Shake", "{0} Shake"), Name));
			AddButton(Keys.SL, FText::Format(LOCTEXT("SL", "{0} SL"), Name));
			AddButton(Keys.SR, FText::Format(LOCTEXT("SR", "{0} SR"), Name));
		}
		AddButton(Home, LOCTEXT("Home", "Joy-Con Home"));
		AddButton(Capture, LOCTEXT("Capture", "Joy-Con Capture"));
		AddButton(C, LOCTEXT("C", "Joy-Con 2 C"));
		AddButton(GL, LOCTEXT("GL", "Pro Controller 2 GL"));
		AddButton(GR, LOCTEXT("GR", "Pro Controller 2 GR"));
	}
}

#undef LOCTEXT_NAMESPACE
