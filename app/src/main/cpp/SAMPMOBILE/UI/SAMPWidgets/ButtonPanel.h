#pragma once

#include <cstdint>
#include "../Widget.h"
#include "../Widgets/Image.h"

class Button;
class Layout;

class ButtonPanel : public Widget {
public:
	ButtonPanel();

	void performLayout() override;
	void draw(ImGuiRenderer* renderer) override;

	void applyHeldKeys();
	void clearHeldKeys();
	uint16_t heldLR() const { return m_heldLR; }
	uint16_t heldUD() const { return m_heldUD; }
	void handleHardwareKey(int androidKeyCode, bool isDown);

private:
	void recomputeHeldAxes();

	/* keys currently held down on the panel; re-pinned every frame in
	 * draw() so they survive GetKeys' per-read memset and engine hook
	 * overwrites (spectator-sync class selection reads them) */
	bool m_heldBKeys[32];
	uint16_t m_heldLR;
	uint16_t m_heldUD;
	bool m_uiLeft = false;
	bool m_uiRight = false;
	bool m_uiUp = false;
	bool m_uiDown = false;
	bool m_hwW = false;
	bool m_hwS = false;
	bool m_hwA = false;
	bool m_hwD = false;
	bool m_hwDpadUp = false;
	bool m_hwDpadDown = false;
	bool m_hwDpadLeft = false;
	bool m_hwDpadRight = false;

	/* minimal quick-key row under the radar: ">>" opens the chat
	 * keyboard, ESC dismisses the top modal, TAB toggles the
	 * scoreboard. The old three-row key grid is gone. */
	Layout* m_row;
	Button* m_open;
	Button* m_esc;
	Button* m_tab;

public:
	class PassengerButton : public Image {
	public:
		PassengerButton();

		void draw(ImGuiRenderer* renderer) override;
		void touchPopEvent() override;
	};
};
