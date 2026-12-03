#include "Button.h"
#include "../ImGuiRenderer.h"
#include "../UISettings.h"

Button::Button(const std::string& caption, float font_size)
{
	m_callback = nullptr;
	m_pressCallback = nullptr;
	m_releaseCallback = nullptr;

	m_label = new Label(caption, ImColor(1.0f, 1.0f, 1.0f), false, font_size);
	this->addChild(m_label);

	m_color = UISettings::buttonColor();
	m_colorFocused = UISettings::buttonFocusedColor();
	m_outlineColor = ImColor(0x55, 0x55, 0x55, 160);
	m_outlineSize = 1.0f;
}

void Button::performLayout()
{
	float padding = UISettings::padding();

	m_label->performLayout();
	this->setSize(m_label->size() + ImVec2(padding * 2.0f * m_padScaleX, padding * 2.0f * m_padScaleY));

	m_label->setPosition((size() - m_label->size()) / 2);
}

void Button::draw(ImGuiRenderer* renderer)
{
	renderer->drawRect(absolutePosition(), absolutePosition() + size(),
			focused() ? m_colorFocused : m_color, true);

	// Outline
	if (m_outlineSize > 0.0f) {
		renderer->drawRect(absolutePosition() + ImVec2(m_outlineSize, m_outlineSize),
				(absolutePosition() + size()) - ImVec2(m_outlineSize, m_outlineSize),
				m_outlineColor, false, m_outlineSize);
	}

	Widget::draw(renderer);
}

void Button::touchPushEvent()
{
	if (m_pressCallback) m_pressCallback();
}

void Button::touchPopEvent()
{
	if (m_callback) m_callback();
}

void Button::focuseEvent(bool focused)
{
	if (!focused && m_releaseCallback) m_releaseCallback();
}
