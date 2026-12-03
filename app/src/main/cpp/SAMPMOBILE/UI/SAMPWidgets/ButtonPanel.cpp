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

#include <cfloat>
#include <cstring>

/* ButtonPanel */


/* Minimal quick-key row under the radar, in 640x480 design space,
 * scaled to the display in performLayout(). Collapsed it shows only
 * ">>" ESC TAB; ">>" expands it to the full row
 * "<<" ESC TAB ALT SPC F G Y H N 2 F8, "<<" collapses it again.
 * Buttons keep their natural (caption) widths, laid out left to
 * right in one row. The old three-row key grid anchored to the
 * bottom-center is gone. */
static constexpr float kPanelPosX = 4.0f;
static constexpr float kPanelPosY = 152.0f;
static constexpr float kRowHeight = 36.0f;
static constexpr float kGap       = 3.5f;

ButtonPanel::ButtonPanel()
{
	m_heldLR = 0;
	m_heldUD = 0;
	memset(m_heldBKeys, 0, sizeof(m_heldBKeys));

	const float fontSize = UISettings::fontSize() / 2.15f;

	m_open = new Button(">>", fontSize);
	m_close = new Button("<<", fontSize);
	m_esc = new Button("ESC", fontSize);
	m_tab = new Button("TAB", fontSize);
	m_alt = new Button("ALT", fontSize);
	m_spc = new Button("SPC", fontSize);
	m_f = new Button("F", fontSize);
	m_g = new Button("G", fontSize);
	m_y = new Button("Y", fontSize);
	m_h = new Button("H", fontSize);
	m_n = new Button("N", fontSize);
	m_2 = new Button("2", fontSize);
	m_f8 = new Button("F8", fontSize);

	auto styleBtn = [](Button* b) {
		if (!b) return;
		b->setColor(ImColor(12, 12, 12, 200));
		b->setColorFocused(ImColor(55, 55, 55, 225));
		b->setOutlineColor(ImColor(115, 115, 115, 130));
		b->setOutlineSize(1.0f);
		b->setPaddingScale(0.60f, 0.45f);
		b->setCaptionColor(ImColor(255, 255, 255, 255));
	};
	for (Button* b : {m_open, m_close, m_esc, m_tab, m_alt, m_spc, m_f, m_g, m_y, m_h, m_n, m_2, m_f8}) {
		styleBtn(b);
	}

	/* ">>" shows the extra keys, "<<" hides them again */
	m_open->setCallback([this]() { setOpened(true); });
	m_close->setCallback([this]() { setOpened(false); });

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

	m_alt->setCallback([]() {
		CPlayerPed* pLocal = pGame ? pGame->FindPlayerPed() : nullptr;
		if (pLocal && pLocal->IsInVehicle()) {
			LocalPlayerKeys.bKeys[ePadKeys::KEY_FIRE] = true;
		}
		else {
			LocalPlayerKeys.bKeys[ePadKeys::KEY_WALK] = true;
		}
	});

	m_spc->setCallback([]() {
		CPlayerPed* pLocal = pGame ? pGame->FindPlayerPed() : nullptr;
		if (pLocal && pLocal->IsInVehicle()) {
			LocalPlayerKeys.bKeys[ePadKeys::KEY_HANDBRAKE] = true;
		}
		else {
			LocalPlayerKeys.bKeys[ePadKeys::KEY_SPRINT] = true;
		}
	});

	m_f->setCallback([]() {
		LocalPlayerKeys.bKeys[ePadKeys::KEY_SECONDARY_ATTACK] = true;
	});

	m_g->setCallback([]() {
		if (pNetGame && pNetGame->GetPlayerPool() && pNetGame->GetPlayerPool()->GetLocalPlayer()) {
			pNetGame->GetPlayerPool()->GetLocalPlayer()->EnterVehicleAsPassenger();
		}
	});

	m_y->setCallback([]() {
		LocalPlayerKeys.bKeys[ePadKeys::KEY_YES] = true;
	});

	m_h->setCallback([]() {
		CPlayerPed* pLocal = pGame ? pGame->FindPlayerPed() : nullptr;
		if (pLocal && pLocal->IsInVehicle() && !pLocal->IsAPassenger()) {
			LocalPlayerKeys.bKeys[ePadKeys::KEY_CROUCH] = true;
		}
		else {
			LocalPlayerKeys.bKeys[ePadKeys::KEY_CTRL_BACK] = true;
		}
	});

	m_n->setCallback([]() {
		LocalPlayerKeys.bKeys[ePadKeys::KEY_NO] = true;
	});

	m_2->setCallback([]() {
		LocalPlayerKeys.bKeys[ePadKeys::KEY_SUBMISSION] = true;
		if (pGame) {
			CPlayerPed* pPed = pGame->FindPlayerPed();
			if (pPed && pPed->IsInVehicle() && !pPed->IsAPassenger()) {
				sa::CVehicle* pVeh = pPed->GetGtaVehicle();
				if (pVeh && GetVehicleSubtype(pVeh) == VEHICLE_SUBTYPE_PLANE) {
					RequestLocalPlaneGearToggle();
				}
			}
		}
	});

	m_f8->setCallback([]() {
		Hooks::requestScreenshot(-1);
	});

	/* row order: toggle first, then the always-visible keys, then the
	 * extra keys that only show while expanded */
	addChild(m_close);
	addChild(m_open);
	addChild(m_esc);
	addChild(m_tab);
	addChild(m_alt);
	addChild(m_spc);
	addChild(m_f);
	addChild(m_g);
	addChild(m_y);
	addChild(m_h);
	addChild(m_n);
	addChild(m_2);
	addChild(m_f8);

	/* start collapsed: only ">>" ESC TAB */
	setOpened(false);
}

void ButtonPanel::performLayout()
{
	Widget* p = parent();
	if (!p) return;

	const ImVec2 disp = p->size();
	const float sx = disp.x / 640.0f;
	const float sy = disp.y / 480.0f;

	const float rowH = kRowHeight * sy;
	const float gapX = kGap * sx;

	/* lay out only the visible buttons, left to right, each at its
	 * natural (caption) width and the common row height */
	Button* buttons[] = {m_close, m_open, m_esc, m_tab,
			m_alt, m_spc, m_f, m_g, m_y, m_h, m_n, m_2, m_f8};

	float totalW = 0.0f;
	for (Button* b : buttons) {
		if (!b || !b->visible()) continue;
		/* drop any fixed size from the previous layout pass so the
		 * natural (caption) width is measured fresh */
		b->setMinSize(ImVec2(0.0f, 0.0f));
		b->setMaxSize(ImVec2(FLT_MAX, FLT_MAX));
		b->performLayout();
		b->setFixedSize(ImVec2(b->width(), rowH));
		b->performLayout();
		totalW += b->width() + gapX;
	}
	if (totalW > 0.0f) totalW -= gapX;

	setFixedSize(ImVec2(totalW, rowH));
	setPosition(ImVec2(kPanelPosX * sx, kPanelPosY * sy));

	float x = 0.0f;
	for (Button* b : buttons) {
		if (!b || !b->visible()) continue;
		b->setPosition(ImVec2(x, 0.0f));
		x += b->width() + gapX;
	}
}

void ButtonPanel::setOpened(bool opened)
{
	m_opened = opened;

	m_open->setVisible(!opened);
	m_close->setVisible(opened);
	m_alt->setVisible(opened);
	m_spc->setVisible(opened);
	m_f->setVisible(opened);
	m_g->setVisible(opened);
	m_y->setVisible(opened);
	m_h->setVisible(opened);
	m_n->setVisible(opened);
	m_2->setVisible(opened);
	if (m_f8) m_f8->setVisible(opened);

	performLayout();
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
