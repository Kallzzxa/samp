#include "ButtonPanel.h"
#include "Chat.h"
#include "Keyboard.h"
#include "NetStats.h"
#include "Scoreboard.h"
#include "VoiceButton.h"
#include "../UI.h"
#include "../UISettings.h"
#include "../Widgets/Button.h"
#include "../Widgets/Layout.h"
#include "../../Client.h"
#include "../../InputArbiter.h"
#include "../../Game/Game.h"
#include "../../Game/Hooks.h"
#include "../../Game/Pad.h"
#include "../../Game/PlayerPed.h"
#include "../../Game/Util.h"
#include "../../Game/Common.h"
#include "../../Net/NetGame.h"
#include "../../Net/LocalPlayer.h"
#include "../../Net/MenuPool.h"
#include "../../Net/VehiclePool.h"
#include "../../Game/Vehicle.h"
#include "../../Settings.h"
#include "../../Java/Java.h"

#include <cstring>

/* ButtonPanel */


/* Minimal quick-key row under the radar, in 640x480 design space,
 * scaled to the display in performLayout(). Only three buttons remain:
 * ">>" opens the chat keyboard, ESC dismisses the top modal, TAB
 * toggles the scoreboard. The old three-row key grid anchored to the
 * bottom-center is gone. */
static constexpr float kPanelPosX  = 5.0f;
static constexpr float kPanelPosY  = 150.0f;
static constexpr float kCellWidth  = 33.0f;
static constexpr float kRowHeight  = 36.0f;
static constexpr float kGap        = 4.0f;

ButtonPanel::ButtonPanel()
{
	m_heldLR = 0;
	m_heldUD = 0;
	memset(m_heldBKeys, 0, sizeof(m_heldBKeys));

	const float fontSize = UISettings::fontSize() / 2.2f;

	m_open = new Button(">>", fontSize);
	m_esc = new Button("ESC", fontSize);
	m_tab = new Button("TAB", fontSize);

	/* ">>" opens the chat keyboard - same path as the T/F6 hardware key */
	m_open->setCallback([]() {
		if (Settings::systemkeyboard()) {
			if (g_java) g_java->showKeyboard(true);
		}
		else if (pUI && pUI->keyboard() && pUI->chat()) {
			pUI->keyboard()->show(pUI->chat());
		}
	});

	m_esc->setCallback([]() {
		InputArbiter::dismissTopNativeModal();
	});

	m_tab->setCallback([]() {
		if (pUI && !pUI->keyboard()->visible()) {
			pUI->scoreboard()->setVisible(!pUI->scoreboard()->visible());
		}

		if (pGame) {
			if (CPlayerPed* pLocal = pGame->FindPlayerPed(); pLocal && !pLocal->IsInVehicle()) {
				LocalPlayerKeys.bKeys[ePadKeys::KEY_ACTION] = true;
			}
		}
	});

	m_row = new Layout(Orientation::HORIZONTAL);
	m_row->setPadding(0.0f);
	m_row->addChild(m_open);
	m_row->addChild(m_esc);
	m_row->addChild(m_tab);

	addChild(m_row);
}

void ButtonPanel::performLayout()
{
	Widget* p = parent();
	if (!p) return;

	const ImVec2 disp = p->size();
	const float sx = disp.x / 640.0f;
	const float sy = disp.y / 480.0f;

	const float rowW = (kCellWidth * 3.0f + kGap * 2.0f) * sx;
	const float rowH = kRowHeight * sy;
	const float gapX = kGap * sx;

	setFixedSize(ImVec2(rowW, rowH));
	setPosition(ImVec2(kPanelPosX * sx, kPanelPosY * sy));

	m_row->setSpacing(gapX);
	m_row->setFixedSize(ImVec2(rowW, rowH));
	m_row->setPosition(ImVec2(0.0f, 0.0f));
	m_row->performLayout();
}

void ButtonPanel::recomputeHeldAxes()
{
	const bool left = m_uiLeft || m_hwA || m_hwDpadLeft;
	const bool right = m_uiRight || m_hwD || m_hwDpadRight;
	const bool up = m_uiUp || m_hwW || m_hwDpadUp;
	const bool down = m_uiDown || m_hwS || m_hwDpadDown;

	const uint16_t prevLR = m_heldLR;
	const uint16_t prevUD = m_heldUD;

	m_heldLR = (left == right) ? 0 : (left ? static_cast<uint16_t>(-128) : static_cast<uint16_t>(128));
	m_heldUD = (up == down) ? 0 : (up ? static_cast<uint16_t>(-128) : static_cast<uint16_t>(128));

	if (prevLR != 0 && m_heldLR == 0) {
		LocalPlayerKeys.wKeyLR = 0;
	}
	if (prevUD != 0 && m_heldUD == 0) {
		LocalPlayerKeys.wKeyUD = 0;
	}
}

void ButtonPanel::clearHeldKeys()
{
	for (int i = 0; i < 32; ++i) {
		if (m_heldBKeys[i]) {
			m_heldBKeys[i] = false;
			if (i < ePadKeys::SIZE) {
				LocalPlayerKeys.bKeys[i] = false;
			}
		}
	}
	m_uiLeft = m_uiRight = m_uiUp = m_uiDown = false;
	m_hwW = m_hwS = m_hwA = m_hwD = false;
	m_hwDpadUp = m_hwDpadDown = m_hwDpadLeft = m_hwDpadRight = false;
	if (m_heldLR != 0) {
		m_heldLR = 0;
		LocalPlayerKeys.wKeyLR = 0;
	}
	if (m_heldUD != 0) {
		m_heldUD = 0;
		LocalPlayerKeys.wKeyUD = 0;
	}
}

void ButtonPanel::applyHeldKeys()
{
	/* re-pin held keys every frame: GetKeys memsets bKeys on each read
	 * and engine pad hooks overwrite LocalPlayerKeys when polled, so a
	 * one-shot write can be lost before the next sync packet goes out */
	for (int i = 0; i < 32; i++) {
		if (m_heldBKeys[i]) {
			LocalPlayerKeys.bKeys[i] = true;
		}
	}
	if (m_heldLR) {
		LocalPlayerKeys.wKeyLR = m_heldLR;
	}
	if (m_heldUD) {
		LocalPlayerKeys.wKeyUD = m_heldUD;
	}
}

void ButtonPanel::draw(ImGuiRenderer* renderer)
{
	applyHeldKeys();
	Widget::draw(renderer);
}

void ButtonPanel::handleHardwareKey(int androidKeyCode, bool isDown)
{
	if (!Settings::kmEnabled()) {
		if (!isDown) {
			clearHeldKeys();
		}
		return;
	}
	if (!pUI || !pGame) return;

	// If in-game ImGui keyboard is open, still process key-up releases so held WASD/fire
	// never latches across modal focus transitions; block new key-down actions except ESC.
	if (isDown && pUI->keyboard() && pUI->keyboard()->visible()) {
		if (androidKeyCode == 111 /* KEYCODE_ESCAPE */) {
			pUI->keyboard()->hide();
		}
		return;
	}

	// If a SA-MP Menu is open, allow keyboard navigation (Up/Down/Enter/Space/F/ESC)
	if (isDown && pNetGame && pNetGame->GetMenuPool() && pNetGame->GetMenuPool()->IsVisible()) {
		if (androidKeyCode == 19 || androidKeyCode == 51) { // DPAD_UP / W
			pNetGame->GetMenuPool()->MoveSelection(-1);
			return;
		}
		if (androidKeyCode == 20 || androidKeyCode == 47) { // DPAD_DOWN / S
			pNetGame->GetMenuPool()->MoveSelection(1);
			return;
		}
		if (androidKeyCode == 66 || androidKeyCode == 62) { // ENTER / SPACE
			pNetGame->GetMenuPool()->SelectCurrentRow();
			return;
		}
		if (androidKeyCode == 34 || androidKeyCode == 111) { // F / ESC
			pNetGame->GetMenuPool()->ExitMenu();
			return;
		}
	}

	CPlayerPed* pPed = pGame->FindPlayerPed();
	bool inVeh = (pPed && pPed->IsInVehicle());

	switch (androidKeyCode) {
		case 48:  // KEYCODE_T
		case 136: // KEYCODE_F6
			if (isDown) {
				clearHeldKeys();
				if (Settings::systemkeyboard()) {
					if (g_java) g_java->showKeyboard(true);
				}
				else if (pUI->keyboard() && pUI->chat()) {
					pUI->keyboard()->show(pUI->chat());
				}
			}
			break;

		case 61: // KEYCODE_TAB
			if (isDown) {
				if (pUI->scoreboard()) {
					pUI->scoreboard()->setVisible(!pUI->scoreboard()->visible());
				}
				if (!inVeh) {
					LocalPlayerKeys.bKeys[ePadKeys::KEY_ACTION] = true;
				}
			}
			break;

		case 135: // KEYCODE_F5
			if (isDown && pUI->netstats()) {
				pUI->netstats()->setClientStatsVisible(!pUI->netstats()->clientStatsVisible());
			}
			break;

		case 137: // KEYCODE_F7
			if (isDown && pUI->chat()) {
				pUI->chat()->setVisible(!pUI->chat()->visible());
			}
			break;

		case 138: // KEYCODE_F8
			if (isDown) {
				Hooks::requestScreenshot(-1);
			}
			break;

		case 140: // KEYCODE_F10
			if (isDown && pUI->netstats()) {
				pUI->netstats()->setServerStatsVisible(!pUI->netstats()->serverStatsVisible());
			}
			break;

		case 111: // KEYCODE_ESCAPE
			if (isDown) {
				InputArbiter::dismissTopNativeModal();
			}
			break;

		case 35: // KEYCODE_G
			if (isDown && pNetGame && pNetGame->GetPlayerPool() && pNetGame->GetPlayerPool()->GetLocalPlayer()) {
				pNetGame->GetPlayerPool()->GetLocalPlayer()->EnterVehicleAsPassenger();
			}
			break;

		case 34: // KEYCODE_F
		case 66: // KEYCODE_ENTER
			if (isDown) {
				LocalPlayerKeys.bKeys[ePadKeys::KEY_SECONDARY_ATTACK] = true;
			}
			break;

		case 53: // KEYCODE_Y
			if (isDown) {
				LocalPlayerKeys.bKeys[ePadKeys::KEY_YES] = true;
			}
			break;

		case 42: // KEYCODE_N
			if (isDown) {
				LocalPlayerKeys.bKeys[ePadKeys::KEY_NO] = true;
			}
			break;

		case 36: // KEYCODE_H
			if (isDown) {
				if (inVeh && pPed && !pPed->IsAPassenger()) {
					LocalPlayerKeys.bKeys[ePadKeys::KEY_CROUCH] = true;
				}
				else {
					LocalPlayerKeys.bKeys[ePadKeys::KEY_CTRL_BACK] = true;
				}
			}
			break;

		case 31: // KEYCODE_C
			if (inVeh) {
				if (isDown) {
					LocalPlayerKeys.bKeys[ePadKeys::KEY_CROUCH] = true;
				}
			}
			else {
				NotifyLocalHardwareCrouchKey(isDown);
			}
			break;

		case 9: // KEYCODE_2
			if (isDown) {
				LocalPlayerKeys.bKeys[ePadKeys::KEY_SUBMISSION] = true;
				if (inVeh && pPed && !pPed->IsAPassenger()) {
					sa::CVehicle* pVeh = pPed->GetGtaVehicle();
					if (pVeh && GetVehicleSubtype(pVeh) == VEHICLE_SUBTYPE_PLANE) {
						RequestLocalPlaneGearToggle();
					}
				}
			}
			break;

		case 45: // KEYCODE_Q
			m_heldBKeys[ePadKeys::KEY_LOOK_LEFT] = isDown;
			if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_LOOK_LEFT] = false;
			break;

		case 33: // KEYCODE_E
			m_heldBKeys[ePadKeys::KEY_LOOK_RIGHT] = isDown;
			if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_LOOK_RIGHT] = false;
			break;

		case 57: // KEYCODE_ALT_LEFT
		case 58: // KEYCODE_ALT_RIGHT
			if (inVeh) {
				m_heldBKeys[ePadKeys::KEY_FIRE] = isDown;
				if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_FIRE] = false;
			}
			else {
				m_heldBKeys[ePadKeys::KEY_WALK] = isDown;
				if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_WALK] = false;
			}
			break;

		case 113: // KEYCODE_CTRL_LEFT
		case 114: // KEYCODE_CTRL_RIGHT
			m_heldBKeys[ePadKeys::KEY_FIRE] = isDown;
			if (!isDown) {
				LocalPlayerKeys.bKeys[ePadKeys::KEY_FIRE] = false;
			}
			else if (pNetGame) {
				pNetGame->SendSpawn();
			}
			break;

		case 62: // KEYCODE_SPACE
		case 59: // KEYCODE_SHIFT_LEFT
		case 60: // KEYCODE_SHIFT_RIGHT
			if (inVeh) {
				m_heldBKeys[ePadKeys::KEY_HANDBRAKE] = isDown;
				if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_HANDBRAKE] = false;
			}
			else {
				m_heldBKeys[ePadKeys::KEY_SPRINT] = isDown;
				if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_SPRINT] = false;
			}
			break;

		case 51: // KEYCODE_W
			m_hwW = isDown;
			recomputeHeldAxes();
			break;
		case 19: // KEYCODE_DPAD_UP
			m_hwDpadUp = isDown;
			recomputeHeldAxes();
			break;

		case 47: // KEYCODE_S
			m_hwS = isDown;
			recomputeHeldAxes();
			break;
		case 20: // KEYCODE_DPAD_DOWN
			m_hwDpadDown = isDown;
			recomputeHeldAxes();
			break;

		case 29: // KEYCODE_A
			m_hwA = isDown;
			recomputeHeldAxes();
			if (isDown && pNetGame) {
				pNetGame->SendPrevClass();
			}
			break;
		case 21: // KEYCODE_DPAD_LEFT
			m_hwDpadLeft = isDown;
			recomputeHeldAxes();
			if (isDown && pNetGame) {
				pNetGame->SendPrevClass();
			}
			break;

		case 32: // KEYCODE_D
			m_hwD = isDown;
			recomputeHeldAxes();
			if (isDown && pNetGame) {
				pNetGame->SendNextClass();
			}
			break;
		case 22: // KEYCODE_DPAD_RIGHT
			m_hwDpadRight = isDown;
			recomputeHeldAxes();
			if (isDown && pNetGame) {
				pNetGame->SendNextClass();
			}
			break;

		case 152: // KEYCODE_NUMPAD_8
			m_heldBKeys[ePadKeys::KEY_ANALOG_UP] = isDown;
			if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_ANALOG_UP] = false;
			break;

		case 146: // KEYCODE_NUMPAD_2
			m_heldBKeys[ePadKeys::KEY_ANALOG_DOWN] = isDown;
			if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_ANALOG_DOWN] = false;
			break;

		case 148: // KEYCODE_NUMPAD_4
			m_heldBKeys[ePadKeys::KEY_ANALOG_LEFT] = isDown;
			if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_ANALOG_LEFT] = false;
			break;

		case 150: // KEYCODE_NUMPAD_6
			m_heldBKeys[ePadKeys::KEY_ANALOG_RIGHT] = isDown;
			if (!isDown) LocalPlayerKeys.bKeys[ePadKeys::KEY_ANALOG_RIGHT] = false;
			break;

		case 30: // KEYCODE_B
		case 50: // KEYCODE_V
			if (pUI->voicebutton() && Settings::voice() && Settings::voiceMicEnable()) {
				if (Settings::voiceMicMode() == 1) {
					if (isDown) {
						pUI->voicebutton()->setRecording(!pUI->voicebutton()->recording());
					}
				}
				else {
					pUI->voicebutton()->setRecording(isDown);
				}
			}
			break;

		default:
			break;
	}
}

/* PassengerButton */

ButtonPanel::PassengerButton::PassengerButton()
		: Image("samp", "gtexture")
{

}

void ButtonPanel::PassengerButton::draw(ImGuiRenderer* renderer)
{
	if (pNetGame) {
		CVehiclePool* pVehiclePool = pNetGame->GetVehiclePool();
		CPlayerPed* pPlayerPed = pGame->FindPlayerPed();

		if (pVehiclePool && pPlayerPed && !pPlayerPed->IsInVehicle() && !pPlayerPed->IsAPassenger()) {
			VEHICLEID ClosetVehicleID = pVehiclePool->FindNearestToLocalPlayerPed();
			if (ClosetVehicleID < MAX_VEHICLES && pVehiclePool->GetSlotState(ClosetVehicleID)) {
				CVehicle* pVehicle = pVehiclePool->GetAt(ClosetVehicleID);
				if (pVehicle && pVehicle->GetDistanceFromLocalPlayerPed() < 4.0f) {
					Image::draw(renderer);
				}
			}
		}
	}
}

void ButtonPanel::PassengerButton::touchPopEvent()
{
	if (pNetGame && pNetGame->GetPlayerPool() && pNetGame->GetPlayerPool()->GetLocalPlayer()) {
		pNetGame->GetPlayerPool()->GetLocalPlayer()->EnterVehicleAsPassenger();
	}
}
