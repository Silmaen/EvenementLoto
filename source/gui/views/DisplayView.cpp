/**
 * @file DisplayView.cpp
 * @author Silmaen
 * @date 22/12/2025
 * Copyright © 2025 All rights reserved.
 * All modification must get authorization from the author.
 */
#include "pch.h"

#include "DisplayView.h"

#include "core/Schedule.h"
#include "core/utilities.h"
#include "gui/Application.h"
#include "gui/utils/Convert.h"
#include "gui/utils/Rendering.h"

#include <imgui.h>

#include <algorithm>

#include <ranges>
#include <utility>

namespace evl::gui::views {

namespace {

/// Smallest font scale of the prize list: a squeezed region must never give a zero or
/// negative scale, which hands the GPU degenerate glyphs.
constexpr float g_minPrizeScale = 0.1f;

/// The prizes worth a line: the empty articles show nothing on the public screen.
auto shownPrizes(const core::SubGameRound& iSub, const bool iGroupBySets, const int iMaxLines)
		-> std::vector<core::AnnouncedPrize> {
	auto shown = core::announcedPrizes(iSub.getPrizes(), iGroupBySets);
	if (iMaxLines > 0 && std::cmp_greater(shown.size(), iMaxLines))
		shown.resize(static_cast<size_t>(iMaxLines));
	return shown;
}

/// Size, at the current font scale, of the list drawn by drawPrizeLines().
auto prizeBlockSize(const std::vector<core::AnnouncedPrize>& iPrizes, const bool iTruncated) -> ImVec2 {
	const float gap = ImGui::CalcTextSize("MMMM").x;
	ImVec2 size{0.0f, 0.0f};
	for (const auto& entry: iPrizes) {
		const auto* prize = entry.prize;
		if (entry.firstOfSet) {
			size.x = std::max(size.x, ImGui::CalcTextSize(std::format("Gagnant {}", entry.set).c_str()).x);
			size.y += ImGui::GetTextLineHeight();
		}
		const auto line = ImGui::CalcTextSize(prize->getDesignation().c_str());
		const auto donor = ImGui::CalcTextSize(prize->getDonor().c_str());
		size.x = std::max(size.x, line.x + (prize->getDonor().empty() ? 0.0f : gap + donor.x));
		size.y += ImGui::GetTextLineHeight();
	}
	if (iTruncated)
		size.y += ImGui::GetTextLineHeight();
	return size;
}

/// One line per prize: the designation on the left, the donor flush right on the same line.
/// A children's round titles each set « Gagnant N »; the sets of the first @p iWinnersFound winners
/// are already given away: they stay readable but step back.
void drawPrizeLines(const std::vector<core::AnnouncedPrize>& iPrizes, const float iWidth, const bool iTruncated,
					const size_t iWinnersFound = 0) {
	const float gap = ImGui::CalcTextSize("MMMM").x;
	const float left = ImGui::GetCursorPosX();
	// Lines packed like a single multi-line text: the block height is lines × line height.
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {ImGui::GetStyle().ItemSpacing.x, 0.0f});
	for (const auto& entry: iPrizes) {
		const auto* prize = entry.prize;
		const bool given = entry.set != 0 && entry.set <= iWinnersFound;
		if (entry.firstOfSet)
			ImGui::TextDisabled("Gagnant %u", entry.set);
		if (given)
			ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
		const auto popGiven = [given]() -> void {
			if (given)
				ImGui::PopStyleColor();
		};
		ImGui::TextUnformatted(prize->getDesignation().c_str());
		if (prize->getDonor().empty()) {
			popGiven();
			continue;
		}
		const float designationWidth = ImGui::CalcTextSize(prize->getDesignation().c_str()).x;
		const float donorWidth = ImGui::CalcTextSize(prize->getDonor().c_str()).x;
		ImGui::SameLine();
		ImGui::SetCursorPosX(left + std::max(iWidth - donorWidth, designationWidth + gap));
		ImGui::TextUnformatted(prize->getDonor().c_str());
		popGiven();
	}
	if (iTruncated)
		ImGui::TextUnformatted("...");
	ImGui::PopStyleVar();
}

void drawImage(const std::string& iTextureName, const math::vec2& iPosition, const math::vec2& iSize) {
	// A cursor move must be followed by an item, or ImGui cannot grow the parent and
	// says so through an assertion. When the region is degenerate — a panel squeezed by
	// a small window — that item is a Dummy rather than nothing at all.
	if (iSize.x() <= 0.0f || iSize.y() <= 0.0f) {
		ImGui::SetCursorPos({iPosition.x(), iPosition.y()});
		ImGui::Dummy({0.0f, 0.0f});
		return;
	}
	auto& app = Application::get();
	const auto& texLib = app.getTextureLibrary();

	if (const uint64_t texId = texLib.getTextureId(iTextureName); texId != 0) {
		const auto imgInfo = texLib.getRawPixels(iTextureName);
		const auto scale =
				std::min(iSize.x() / static_cast<float>(imgInfo.width), iSize.y() / static_cast<float>(imgInfo.height));
		const ImVec2 adaptedSize = {static_cast<float>(imgInfo.width) * scale,
									static_cast<float>(imgInfo.height) * scale};
		ImGui::SetCursorPos({iPosition.x() + (iSize.x() - adaptedSize.x) * 0.5f,
							 iPosition.y() + (iSize.y() - adaptedSize.y) * 0.5f});
		ImGui::Image(texId, adaptedSize);
	} else {
		ImGui::SetCursorPos({iPosition.x(), iPosition.y()});
		utils::adaptTextToRegion("<no logo>", {.autoRegion = false,
											   .contentSize = iSize,
											   .vCenter = true,
											   .hCenter = true,
											   .drawText = true,
											   .textAdapt = ""});
	}
}

void loadEventImages(const core::Event& iEvent) {
	auto& app = Application::get();
	auto& texLib = app.getTextureLibrary();
	// Organizer logo
	if (const std::string organizerLogoPath = iEvent.getOrganizerLogoFull().string(); !organizerLogoPath.empty()) {
		if (texLib.getOrLoadTextureId("logo_organizer", organizerLogoPath) == 0) {
			log_warning("Failed to load organizer logo from '{}'", organizerLogoPath);
		}
	}
	// Event logo
	if (const std::string eventLogoPath = iEvent.getLogoFull().string(); !eventLogoPath.empty()) {
		if (texLib.getOrLoadTextureId("logo_event", eventLogoPath) == 0) {
			log_warning("Failed to load event logo from '{}'", eventLogoPath);
		}
	}
}

auto loadSlideFolderImages(const std::filesystem::path& iFolderPath) -> size_t {
	auto& app = Application::get();
	auto& texLib = app.getTextureLibrary();
	if (!exists(iFolderPath) || !is_directory(iFolderPath)) {
		log_warning("Slide folder '{}' does not exist or is not a directory", iFolderPath.string());
		return 0;
	}
	size_t slideIndex = 0;
	for (const auto& entry: std::filesystem::directory_iterator(iFolderPath)) {
		if (entry.is_regular_file()) {
			const auto ext = entry.path().extension().string();
			if (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp") {
				const std::string textureName = std::format("slide_{}", slideIndex);
				if (texLib.getOrLoadTextureId(textureName, entry.path().string()) == 0) {
					log_warning("Failed to load slide image from '{}'", entry.path().string());
				} else {
					slideIndex++;
				}
			}
		}
	}
	return slideIndex;
}

/**
 * @brief Every number with how often it came out, the ones never drawn standing out.
 *
 * Players ask which numbers are « hot » and which have not come yet: cold to hot from blue
 * to orange, and an outline on the numbers still to come out.
 * @param iCounts One count per number, number 1 first.
 * @param iSize The room available.
 */
void drawFrequencyGrid(const core::Statistics::pick_list& iCounts, const ImVec2& iSize) {
	const ImVec2 origin = ImGui::GetCursorScreenPos();
	ImGui::Dummy(iSize);
	if (iCounts.size() < 90 || iSize.x < 10.0f || iSize.y < 10.0f)
		return;
	auto* draw = ImGui::GetWindowDrawList();
	const auto most = std::max<uint32_t>(*std::ranges::max_element(iCounts), 1U);
	const float cellWidth = iSize.x / 10.0f;
	const float cellHeight = iSize.y / 9.0f;
	const float scale =
			std::min(cellWidth / ImGui::CalcTextSize("00").x, cellHeight / ImGui::GetTextLineHeight()) * 0.5f;
	auto* font = ImGui::GetFont();
	for (size_t i = 0; i < 90; ++i) {
		const size_t column = i % 10;
		const size_t row = i / 10;
		const float x = origin.x + static_cast<float>(column) * cellWidth;
		const float y = origin.y + static_cast<float>(row) * cellHeight;
		const ImVec2 min{x + 2.0f, y + 2.0f};
		const ImVec2 max{x + cellWidth - 2.0f, y + cellHeight - 2.0f};
		const float heat = static_cast<float>(iCounts[i]) / static_cast<float>(most);
		const ImU32 fill = iCounts[i] == 0 ? IM_COL32(25, 25, 30, 255)
										   : ImGui::ColorConvertFloat4ToU32({0.15f + 0.85f * heat, 0.35f + 0.1f * heat,
																			 0.85f - 0.75f * heat, 1.0f});
		draw->AddRectFilled(min, max, fill, 4.0f);
		if (iCounts[i] == 0)
			draw->AddRect(min, max, IM_COL32(80, 200, 255, 255), 4.0f, 0, 3.0f);
		const std::string label = std::format("{}", i + 1);
		const std::string count = std::format("{}", iCounts[i]);
		const float labelPx = ImGui::GetFontSize() * scale;
		const float countPx = labelPx * 0.55f;
		const ImVec2 labelSize = font->CalcTextSizeA(labelPx, FLT_MAX, 0.0f, label.c_str());
		const ImVec2 countSize = font->CalcTextSizeA(countPx, FLT_MAX, 0.0f, count.c_str());
		draw->AddText(font, labelPx, {x + (cellWidth - labelSize.x) * 0.5f, y + cellHeight * 0.08f},
					  IM_COL32(255, 255, 255, 255), label.c_str());
		draw->AddText(font, countPx, {x + (cellWidth - countSize.x) * 0.5f, y + cellHeight * 0.58f},
					  IM_COL32(255, 255, 255, 200), count.c_str());
	}
}

}// namespace

DisplayView::DisplayView(core::Event& iEvent)
	: m_currentEvent{iEvent}, m_monitorKey{core::getSettings()->getValue<std::string>("gui/display_monitor", "")} {}

DisplayView::~DisplayView() = default;

void DisplayView::onUpdate() {
	auto& style = ImGui::GetStyle();
	const auto style_backup = style;
	applyCommonStyle();
	auto& app = Application::get();
	m_currentEvent = app.getCurrentEvent();
	loadEventImages(m_currentEvent);
	ImGuiWindowFlags flags = ImGuiWindowFlags_None;
	const auto monitors = app.getMonitorsInfo();
	// Full screen on the control window's own screen would hide the controls.
	if (displayCandidates(monitors).empty() && m_fullscreen) {
		m_fullscreen = false;
		m_lastFullscreen = true;
	}
	if (monitors.empty()) {
		style = style_backup;
		return;
	}
	const size_t monitorIndex = getMonitor(monitors);
	const auto& desiredMonitor = monitors[monitorIndex];
	const math::vec4 windowed{static_cast<float>(desiredMonitor.workAreaPosition.x()) + 50.0f,
							  static_cast<float>(desiredMonitor.workAreaPosition.y()) + 50.0f,
							  static_cast<float>(desiredMonitor.workAreaSize.x()) - 200.0f,
							  static_cast<float>(desiredMonitor.workAreaSize.y()) - 200.0f};
	if (m_fullscreen) {
		// The whole screen, not its work area: the work area leaves out the panels, and
		// under X11 it is one rectangle for the whole desktop, so a taskbar on one screen
		// shaved a strip off the others. A borderless window covering the monitor
		// exactly is also what window managers recognise as full screen.
		ImGui::SetNextWindowPos(
				{static_cast<float>(desiredMonitor.position.x()), static_cast<float>(desiredMonitor.position.y())},
				ImGuiCond_Always);
		ImGui::SetNextWindowSize(
				{static_cast<float>(desiredMonitor.size.x()), static_cast<float>(desiredMonitor.size.y())},
				ImGuiCond_Always);
		flags |= ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings;
	} else if (m_lastFullscreen) {
		ImGui::SetNextWindowPos({windowed.x(), windowed.y()}, ImGuiCond_Always);
		ImGui::SetNextWindowSize({windowed.z(), windowed.w()}, ImGuiCond_Always);
	}
	m_lastFullscreen = m_fullscreen;
	if (ImGui::Begin("DisplayView", nullptr, flags)) {
		renderContent();
	}
	// On its own screen the display has a platform window of its own, which is the one
	// asked to go full screen; inside the control window there is nothing to ask.
	app.getMainWindow().bindToMonitor(ImGui::GetWindowViewport()->PlatformHandle,
									  m_fullscreen ? std::optional{monitorIndex} : std::nullopt, windowed);
	ImGui::End();
	style = style_backup;
}

void DisplayView::setMonitor(const MonitorInfo& iMonitor) {
	m_monitorKey = iMonitor.key();
	core::getSettings()->setValue("gui/display_monitor", m_monitorKey);
	log_info("Écran d'affichage : {}", m_monitorKey);
}

void DisplayView::setFontScale(const float iScale) const { ImGui::SetWindowFontScale(iScale * m_contentScale); }

void DisplayView::renderTitle(const std::string& iTitle, const math::vec2& iRegion, const float iExtraScale) const {
	// Part title
	const auto gui_settings = core::getSettings()->extract("gui");
	ImGui::SetCursorPosY(iRegion.y() * 0.05f);

	if (const auto scale = gui_settings.getValue("title_scale", 4.0f) * iExtraScale; scale > 0.0f) {
		setFontScale(scale);
	}
	const ImVec2 titleSize = ImGui::CalcTextSize(iTitle.c_str());
	ImGui::SetCursorPosX((iRegion.x() - titleSize.x) * 0.5f);
	ImGui::Text("%s", iTitle.c_str());
	setFontScale(1.0f);
}

void DisplayView::renderInline(const math::vec2& iSize) {
	auto& app = Application::get();
	const auto monitors = app.getMonitorsInfo();
	if (monitors.empty() || iSize.x() <= 0.0f || iSize.y() <= 0.0f)
		return;
	m_currentEvent = app.getCurrentEvent();
	loadEventImages(m_currentEvent);

	const auto& target = monitors[getMonitor(monitors)];
	const math::vec2 screen{static_cast<float>(target.size.x()), static_cast<float>(target.size.y())};
	// The miniature keeps the projector's aspect ratio: a faithful reduction, letterboxed
	// in the region the tab gives it, and the same factor drives every font scale.
	const float fit = std::min(iSize.x() / screen.x(), iSize.y() / screen.y());
	const math::vec2 frame{screen.x() * fit, screen.y() * fit};

	auto& style = ImGui::GetStyle();
	const auto style_backup = style;
	applyCommonStyle();
	m_contentScale = fit;
	ImGui::SetCursorPosX(ImGui::GetCursorPosX() + (iSize.x() - frame.x()) * 0.5f);
	if (ImGui::BeginChild("DisplayMiniature", {frame.x(), frame.y()}, ImGuiChildFlags_Borders)) {
		renderContent();
	}
	ImGui::EndChild();
	m_contentScale = 1.0f;
	style = style_backup;
}

void DisplayView::renderContent() {
	// Render based on event status
	if (m_previewMode) {
		const auto currentRound = m_currentEvent.getGameRound(static_cast<uint32_t>(m_previewRound));
		if (currentRound == m_currentEvent.endRounds()) {
			ImGui::TextDisabled("Invalid round to preview");
			return;
		}
		if (currentRound->getType() == core::GameRound::Type::Pause) {
			renderEventPause();
		} else {
			m_currentDiapoIndex = 0;
			m_totalDiapoImages = 0;
			m_diapoTried = false;
			m_diapoChanged = core::clock::now();
			renderRoundReady();
		}
	} else {
		switch (m_currentEvent.getStatus()) {
			case core::Event::Status::Ready:
			case core::Event::Status::EventStarting:
				renderEventStart();
				break;
			case core::Event::Status::GameRunning:
				if (const auto currentRound = m_currentEvent.getCurrentGameRound();
					currentRound->getStatus() == core::GameRound::Status::Running) {
					if (currentRound->getType() == core::GameRound::Type::Pause) {
						renderEventPause();
					} else {
						m_currentDiapoIndex = 0;
						m_totalDiapoImages = 0;
						m_diapoTried = false;
						m_diapoChanged = core::clock::now();
						if (currentRound->getCurrentSubRound()->getStatus() == core::SubGameRound::Status::PreScreen) {
							renderRoundReady();
						} else {
							renderRoundRunning();
						}
					}
				} else {
					renderRoundEnd();
				}
				break;
			case core::Event::Status::DisplayRules:
				renderEventRules();
				break;
			case core::Event::Status::EventEnding:
				renderEventEnd();
				break;
			case core::Event::Status::Invalid:
			case core::Event::Status::MissingParties:
			case core::Event::Status::Finished:
				ImGui::TextDisabled("Invalid event state");
				break;
		}
	}
}

void DisplayView::renderEventStart() const {
	const float contentWidth = ImGui::GetContentRegionAvail().x;
	const float contentHeight = ImGui::GetContentRegionAvail().y;
	const auto gui_settings = core::getSettings()->extract("gui");

	// Top row: Organizer logo (left) and organizer name (right)
	if (ImGui::BeginChild("TopRow", {0, contentHeight * 0.15f}, ImGuiChildFlags_None)) {
		// Organizer logo on the left
		if (ImGui::BeginChild("OrganizerLogo", {contentWidth * 0.2f, 0}, ImGuiChildFlags_None)) {
			drawImage("logo_organizer", {0, 0}, {ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y});
		}
		ImGui::EndChild();

		ImGui::SameLine();

		// Spacer
		ImGui::SetCursorPosX(ImGui::GetCursorPosX() + contentWidth * 0.3f);
		ImGui::SameLine();

		// Organizer name on the right
		if (ImGui::BeginChild("OrganizerName", {0, 0}, ImGuiChildFlags_None)) {
			const char* organizerName = m_currentEvent.getOrganizerName().c_str();
			const ImVec2 nameSize = ImGui::CalcTextSize(organizerName);
			ImGui::SetCursorPos({ImGui::GetContentRegionAvail().x - nameSize.x,
								 (ImGui::GetContentRegionAvail().y - nameSize.y) * 0.5f});
			ImGui::Text("%s", organizerName);
		}
		ImGui::EndChild();
	}
	ImGui::EndChild();

	// Event title
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + contentHeight * 0.05f);
	if (const float scale = gui_settings.getValue("title_scale", 4.0f); scale > 0.f)
		setFontScale(scale);
	const ImVec2 titleSize = ImGui::CalcTextSize(m_currentEvent.getName().c_str());
	ImGui::SetCursorPosX((contentWidth - titleSize.x) * 0.5f);
	ImGui::Text("%s", m_currentEvent.getName().c_str());
	setFontScale(1.0);

	// Event logo (centered, large area)
	const float logoAreaHeight = contentHeight * 0.5f;
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + contentHeight * 0.05f);
	if (ImGui::BeginChild("EventLogo", {0, logoAreaHeight}, ImGuiChildFlags_None)) {
		drawImage("logo_event", {ImGui::GetContentRegionAvail().x * 0.1f, 0},
				  {ImGui::GetContentRegionAvail().x * 0.8f, ImGui::GetContentRegionAvail().y});
	}
	ImGui::EndChild();

	// Bottom row: Location (left) and date (right)
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + contentHeight * 0.05f);
	if (ImGui::BeginChild("BottomRow", {0, 0}, ImGuiChildFlags_None)) {
		// Location on the left
		if (ImGui::BeginChild("EventLocation", {contentWidth * 0.4f, 0}, ImGuiChildFlags_None)) {
			const char* location = m_currentEvent.getLocation().c_str();
			ImGui::SetCursorPosY((ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeight()) * 0.5f);
			ImGui::Text("%s", location);
		}
		ImGui::EndChild();

		ImGui::SameLine();
		ImGui::SetCursorPosX(contentWidth * 0.6f);
		ImGui::SameLine();

		// Date on the right
		if (ImGui::BeginChild("EventDate", {0, 0}, ImGuiChildFlags_None)) {
			const auto dateStr = core::formatCalendar(m_currentEvent.getStarting());
			const ImVec2 dateSize = ImGui::CalcTextSize(dateStr.c_str());
			ImGui::SetCursorPos({ImGui::GetContentRegionAvail().x - dateSize.x,
								 (ImGui::GetContentRegionAvail().y - dateSize.y) * 0.5f});
			ImGui::Text("%s", dateStr.c_str());
		}
		ImGui::EndChild();
	}
	ImGui::EndChild();
}

void DisplayView::renderEventRules() const {
	renderTitle("Règlement", utils::imVec2ToVec2(ImGui::GetContentRegionAvail()));
	drawImage("logo_organizer", {0, 0},
			  {ImGui::GetContentRegionAvail().x * 0.1f, ImGui::GetContentRegionAvail().x * 0.1f});
	drawImage("logo_organizer", {ImGui::GetContentRegionAvail().x * 0.9f, 0},
			  {ImGui::GetContentRegionAvail().x * 0.1f, ImGui::GetContentRegionAvail().x * 0.1f});

	constexpr float paddingX = 0.1f;
	ImGui::SetCursorPos({ImGui::GetContentRegionAvail().x * paddingX,
						 ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.1f});

	if (ImGui::BeginChild("RulesContent", {ImGui::GetContentRegionAvail().x * (1 - 2 * paddingX), 0},
						  ImGuiChildFlags_None, ImGuiWindowFlags_NoInputs)) {
		ImGui::TextWrapped("%s", m_currentEvent.getRules().c_str());
	}
	ImGui::EndChild();
}

void DisplayView::renderRoundReady() const {
	const auto gui_settings = core::getSettings()->extract("gui");
	const auto& style = ImGui::GetStyle();
	math::vec2 region = utils::imVec2ToVec2(ImGui::GetContentRegionAvail());
	auto currentRound = m_currentEvent.getCurrentGameRound();
	if (m_previewMode)
		currentRound = m_currentEvent.getGameRound(static_cast<uint32_t>(m_previewRound));
	if (currentRound == m_currentEvent.endRounds()) {
		return;
	}
	auto currentSubRound = currentRound->getCurrentSubRound();
	if (m_previewMode)
		currentSubRound = currentRound->getSubRound(static_cast<uint32_t>(m_previewSubRound));

	// Part title
	const std::string title = std::format("{} - {}", currentRound->getDisplayName(),
										  currentRound->getSubRoundLabel(static_cast<size_t>(
												  std::distance<core::GameRound::sub_rounds_type::const_iterator>(
														  currentRound->beginSubRound(), currentSubRound))));
	renderTitle(title, region, 1.5f);
	const float titleHeight = ImGui::GetCursorPosY();
	region.y() -= titleHeight;

	// Frame box with round info (centered)
	const float frameHeight = region.y() * 0.65f;
	const float frameWidth = region.x() * 0.90f;

	const ImVec2 vSize = ImGui::CalcTextSize("Valeur");
	const auto value_scale = gui_settings.getValue("value_scale", 3.f);
	const auto price_scale = gui_settings.getValue("prices_scale", 2.5f);
	const std::string valueText = std::format("{:.2f} €", currentSubRound->getValue());
	const ImVec2 valueSize = ImGui::CalcTextSize(valueText.c_str());
	const float valueHeight = (value_scale > 0 ? value_scale * valueSize.y : valueSize.y) + vSize.y +
							  style.ItemSpacing.y * 2 + style.FramePadding.y + style.SeparatorTextPadding.y * 2.0f;

	ImGui::SetCursorPosX((region.x() - frameWidth) * 0.5f);
	if (ImGui::BeginChild("RoundInfoFrame", {frameWidth, frameHeight}, ImGuiChildFlags_Borders)) {
		// SubRound prices
		// The font shrinks until the whole list fits above the value area, however many prizes.
		setFontScale(1.0f);
		const bool showPrizes = currentRound->isShowingPrizes();
		const bool childRound = currentRound->getType() == core::GameRound::Type::Enfant;
		const auto shown =
				showPrizes ? shownPrizes(*currentSubRound, childRound, 0) : std::vector<core::AnnouncedPrize>{};
		const auto block = prizeBlockSize(shown, false);
		const float availWidth = ImGui::GetContentRegionAvail().x;
		const float availHeight = std::max(frameHeight - valueHeight - ImGui::GetCursorPosY(), 1.0f);
		float scale = price_scale > 0.0f ? price_scale : 1.0f;
		if (block.y * scale > availHeight)
			scale = availHeight / block.y;
		if (block.x * scale > availWidth)
			scale = availWidth / block.x;
		setFontScale(std::max(scale, g_minPrizeScale));
		drawPrizeLines(shown, availWidth, false);
		setFontScale(1.0f);

		// Value area at bottom of frame — left empty with the prizes: the page is shown, not filled.
		if (showPrizes) {
			ImGui::SetCursorPosY(frameHeight - valueHeight);
			ImGui::Separator();
			// Value label
			ImGui::SetCursorPosX((frameWidth - vSize.x) * 0.5f);
			ImGui::Text("Valeur");
			// Value display
			ImGui::SetCursorPosX((frameWidth - valueSize.x * value_scale) * 0.5f);
			if (value_scale > 0.0f)
				setFontScale(value_scale);
			ImGui::Text("%s", valueText.c_str());
			setFontScale(1.0f);
		} else {
			// A cursor move is always followed by an item.
			ImGui::Dummy({0.0f, 0.0f});
		}
	}
	ImGui::EndChild();

	// Logo area (centered, large)
	// Everything that is left under the frame, whatever the window size: the logo fits
	// that box by itself, keeping its proportions (drawImage), so nothing is guessed.
	const float logoHeight = std::max(ImGui::GetContentRegionAvail().y - style.ItemSpacing.y, 1.0f);
	if (ImGui::BeginChild("LogoArea", {0, logoHeight}, ImGuiChildFlags_None,
						  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
		// A pixel or two of margin: the image's own rounding must not trigger a scroll.
		const auto avail = ImGui::GetContentRegionAvail();
		drawImage("logo_organizer", {0, 0}, {avail.x, avail.y - 2.0f});
	}
	ImGui::EndChild();
}

void DisplayView::renderRoundRunning() const {
	if (m_previewMode)// nothing to render in preview mode
		return;

	const auto currentRound = m_currentEvent.getCurrentGameRound();
	if (currentRound == m_currentEvent.endRounds()) {
		return;
	}
	const auto currentSubRound = currentRound->getCurrentSubRound();

	const auto gui_settings = core::getSettings()->extract("gui");
	const auto& style = ImGui::GetStyle();
	math::vec2 region = utils::imVec2ToVec2(ImGui::GetContentRegionAvail());

	// Part title
	ImGui::SetCursorPosY(region.y() * 0.05f);
	const std::string title = std::format("{} - {}", currentRound->getDisplayName(),
										  currentRound->getSubRoundLabel(static_cast<size_t>(
												  std::distance<core::GameRound::sub_rounds_type::const_iterator>(
														  currentRound->beginSubRound(), currentSubRound))));
	if (const auto scale = gui_settings.getValue("title_scale", 4.0f); scale > 0.0f) {
		setFontScale(scale);
	}
	const ImVec2 titleSize = ImGui::CalcTextSize(title.c_str());
	ImGui::SetCursorPosX((region.x() - titleSize.x) * 0.5f);
	ImGui::Text("%s", title.c_str());
	setFontScale(1.0f);

	// Grid area on left, info on right
	const float leftPanelWidth = ImGui::GetContentRegionAvail().x * 0.8f;
	const float contentHeight = ImGui::GetContentRegionAvail().y * 0.8f;

	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.05f);
	const auto nextPos = ImGui::GetCursorPosY() + contentHeight;
	// Left panel - Number grid
	if (ImGui::BeginChild("NumberGridPanel", {leftPanelWidth, contentHeight}, ImGuiChildFlags_Borders)) {
		// Render 9x10 grid
		const ImVec2 availWidth = ImGui::GetContentRegionAvail();
		const math::vec2 spacing = gui_settings.getValue("grid_button_spacing", math::vec2{0.0f, 0.0f});
		const ImVec2 buttonSize{(availWidth.x - spacing.x() * 9) / 10.0f, (availWidth.y - spacing.y() * 8) / 9.0f};

		const auto buttonColor = gui_settings.getValue("grid_background_color", math::vec4{0.1f, 0.1f, 0.1f, 1.0f});

		const auto fading = gui_settings.getValue("fade_numbers", true);
		const auto fadingCount = gui_settings.getValue("fade_amount", 3);
		const auto fadingStrength = gui_settings.getValue("fade_strength", 0.5f);
		const auto buttonColorActiveLast =
				gui_settings.getValue("selected_number_color", math::vec4{1.f, 0.44f, 0.f, 1.0f});
		const auto buttonColorActivePrev = buttonColorActiveLast * (1.f - fadingStrength);
		const auto buttonColorActive = buttonColorActivePrev * (1.f - fadingStrength);
		const auto gridTextScale = gui_settings.getValue("grid_text_scale", 0.9f);
		const auto drawnNumbers = currentRound->getAllDraws();

		for (uint8_t row = 0; row < 9; ++row) {
			for (uint8_t col = 0; col < 10; ++col) {
				const uint8_t number = row * 10 + col + 1;
				ImGui::SetCursorPos({static_cast<float>(col) * (buttonSize.x + spacing.x()) + style.WindowPadding.x,
									 static_cast<float>(row) * (buttonSize.y + spacing.y()) + style.WindowPadding.y});
				if (auto it = std::ranges::find(std::ranges::reverse_view(drawnNumbers), number);
					it != drawnNumbers.rend()) {
					if (fading) {
						// Determine how recent the number was drawn
						if (const auto index = std::distance(drawnNumbers.rbegin(), it); index == 0) {// Most recent
							ImGui::PushStyleColor(ImGuiCol_Button, utils::vec4ToImVec4(buttonColorActiveLast));
						} else if (std::cmp_less(index, fadingCount + 1)) {// Within fading range
							ImGui::PushStyleColor(ImGuiCol_Button, utils::vec4ToImVec4(buttonColorActivePrev));
						} else {
							ImGui::PushStyleColor(ImGuiCol_Button, utils::vec4ToImVec4(buttonColorActive));
						}
					} else {
						ImGui::PushStyleColor(ImGuiCol_Button, utils::vec4ToImVec4(buttonColorActive));
					}
				} else {
					ImGui::PushStyleColor(ImGuiCol_Button, utils::vec4ToImVec4(buttonColor));
				}
				const std::string label = std::format("{}", number);
				const ImVec2 textSize = ImGui::CalcTextSize(label.c_str());
				const float scaleX = buttonSize.x / textSize.x;
				const float scaleY = buttonSize.y / textSize.y;
				if (const float scale = std::min(scaleX, scaleY) * gridTextScale; scale > 0.f)
					setFontScale(scale);
				// A cell under the mouse must not look drawn: hovered and pressed keep its colour.
				const ImVec4 cell = ImGui::GetStyleColorVec4(ImGuiCol_Button);
				ImGui::PushStyleColor(ImGuiCol_ButtonHovered, cell);
				ImGui::PushStyleColor(ImGuiCol_ButtonActive, cell);
				ImGui::Button(label.c_str(), buttonSize);
				setFontScale(1.0f);
				ImGui::PopStyleColor(3);
			}
		}
	}
	ImGui::EndChild();

	ImGui::SameLine();

	// Right panel - Info and display
	if (ImGui::BeginChild("InfoPanel", {0, 0}, ImGuiChildFlags_Borders)) {
		const float fullWidth = ImGui::GetContentRegionAvail().x;
		// Current draw
		ImGui::Text("Numéro tiré");
		ImGui::Separator();

		// The clocks first, since they decide how much is left for the logo: as large as
		// asked, but never so large that the duration and the time collide.
		const auto now = core::clock::now();
		const std::string durationStr = core::formatDuration(now - currentSubRound->getStarting());
		const std::string nowStr = core::formatClockNoSecond(now);
		const float textHeight = ImGui::GetTextLineHeight();
		const float figuresWidth = ImGui::CalcTextSize(durationStr.c_str()).x + ImGui::CalcTextSize(nowStr.c_str()).x;
		const float wantedScale = std::max(gui_settings.getValue("time_scale", 2.4f), 0.5f);
		const float timeScale = figuresWidth > 0.0f
										? std::min(wantedScale, (fullWidth - style.ItemSpacing.x * 2.0f) / figuresWidth)
										: wantedScale;
		const float timingHeight = textHeight * (1.0f + timeScale) + style.ItemSpacing.y * 3.0f + style.SeparatorSize;

		const auto drawnNumbers = currentRound->getAllDraws();
		const std::string lastNumberText = drawnNumbers.empty() ? "--" : std::format("{}", drawnNumbers.back());
		ImGui::BeginGroup();
		utils::adaptTextToRegion(lastNumberText, {.autoRegion = false,
												  .contentSize = {fullWidth, ImGui::GetContentRegionAvail().y * 0.45f},
												  .vCenter = false,
												  .hCenter = true,
												  .drawText = true,
												  .textAdapt = "00"});
		ImGui::EndGroup();

		// Logo: everything between the number and the clocks, as large as the narrower
		// side allows, centred both ways.
		const ImVec2 logoOrigin = ImGui::GetCursorPos();
		const float logoHeight = ImGui::GetContentRegionAvail().y - timingHeight - style.ItemSpacing.y;
		if (logoHeight > 0.0f)
			drawImage("logo_organizer", {logoOrigin.x, logoOrigin.y}, {fullWidth, logoHeight});
		ImGui::SetCursorPos({logoOrigin.x, logoOrigin.y + std::max(logoHeight, 0.0f) + style.ItemSpacing.y});

		if (ImGui::BeginChild("##TimingInfo", {0, timingHeight}, ImGuiChildFlags_None,
							  ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse)) {
			ImGui::BeginGroup();
			ImGui::Text("Durée partie");
			ImGui::Separator();
			setFontScale(timeScale);
			ImGui::Text("%s", durationStr.c_str());
			setFontScale(1.0f);
			ImGui::EndGroup();

			ImGui::SameLine();
			ImGui::SetCursorPosX(fullWidth - ImGui::CalcTextSize(nowStr.c_str()).x * timeScale);

			ImGui::BeginGroup();
			ImGui::Text("Heure");
			ImGui::Separator();
			setFontScale(timeScale);
			ImGui::Text("%s", nowStr.c_str());
			setFontScale(1.0f);
			ImGui::EndGroup();
		}
		// Appelé quoi qu'ait renvoyé BeginChild : à l'intérieur du bloc, il était sauté
		// dès que l'enfant était rogné, et le End() de la fenêtre échouait alors sur une
		// assertion — un plantage en pleine partie pour un panneau un peu trop étroit.
		ImGui::EndChild();
	}
	ImGui::EndChild();

	// Subround info at bottom
	ImGui::SetCursorPosY(nextPos);
	if (ImGui::BeginChild("SubRoundInfo", {leftPanelWidth, 0}, ImGuiChildFlags_None) &&
		currentRound->isShowingPrizes()) {
		const auto currentWidth = ImGui::GetContentRegionAvail().x;
		const auto truncate_price = gui_settings.getValue("truncate_price", false);
		const auto truncate_price_lines = gui_settings.getValue("truncate_price_lines", 3);
		const auto value_scale = gui_settings.getValue("value_scale", 3.0f) * 0.8f;
		auto price_scale = gui_settings.getValue("prices_scale", 2.5f) * 0.8f;
		const std::string priceText = std::format("{:.2f} €", currentSubRound->getValue());
		const auto valueSize =
				std::max(ImGui::CalcTextSize(priceText.c_str()).x, ImGui::CalcTextSize("Valeur").x) * value_scale;
		// A children's round gives one set after the other: the one at stake must stay visible.
		const bool isChild = currentRound->getType() == core::GameRound::Type::Enfant;
		const auto allShown = shownPrizes(*currentSubRound, isChild, 0);
		const auto shown =
				shownPrizes(*currentSubRound, isChild, truncate_price && !isChild ? truncate_price_lines : 0);
		const bool truncated = shown.size() < allShown.size();
		const float blockWidth = std::max(currentWidth - valueSize - style.WindowPadding.x * 2.0f, 1.0f);
		auto tSize = prizeBlockSize(shown, truncated);
		tSize.x *= (price_scale > 0.0f ? price_scale : 1.0f);
		tSize.y *= (price_scale > 0.0f ? price_scale : 1.0f);
		if (tSize.y > ImGui::GetContentRegionAvail().y) {
			// Adjust size to fit
			price_scale *= ImGui::GetContentRegionAvail().y / tSize.y;
		}
		if (tSize.x > blockWidth)
			price_scale *= blockWidth / tSize.x;
		ImGui::BeginGroup();
		setFontScale(std::max(price_scale, g_minPrizeScale));
		drawPrizeLines(shown, blockWidth, truncated, isChild ? currentSubRound->getWinnersFound() : 0);
		setFontScale(1.0f);
		ImGui::EndGroup();

		ImGui::SameLine();

		ImGui::SetCursorPosX(currentWidth - valueSize - style.WindowPadding.x);
		ImGui::BeginGroup();
		if (value_scale > 0.0f)
			setFontScale(value_scale * 0.5f);
		ImGui::Text("Valeur");
		if (value_scale > 0.0f)
			setFontScale(value_scale);
		ImGui::Text("%s", priceText.c_str());
		setFontScale(1.0f);
		ImGui::EndGroup();
	}
	ImGui::EndChild();
}

void DisplayView::renderRoundEnd() const {
	if (m_previewMode)// nothing to render in preview mode
		return;
	// The end screen of a pause is the call back to the game, not the end of one.
	const auto round = m_currentEvent.getCurrentGameRound();
	const bool afterPause = round != m_currentEvent.endRounds() && round->getType() == core::GameRound::Type::Pause;
	renderTitle(afterPause ? "Reprise du Jeu" : "Fin de la partie",
				{ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y}, 2.0f);
	drawImage("logo_organizer", {0, 0},
			  {ImGui::GetContentRegionAvail().x * 0.1f, ImGui::GetContentRegionAvail().x * 0.1f});
	drawImage("logo_organizer", {ImGui::GetContentRegionAvail().x * 0.9f, 0},
			  {ImGui::GetContentRegionAvail().x * 0.1f, ImGui::GetContentRegionAvail().x * 0.1f});


	setFontScale(1.5f);
	const char* message = afterPause ? "Veuillez regagner vos places." : "Veuillez démarquer vos cartons.";
	const ImVec2 msgSize = ImGui::CalcTextSize(message);
	ImGui::SetCursorPos({(ImGui::GetContentRegionAvail().x - msgSize.x) * 0.5f,
						 ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.15f});
	ImGui::TextUnformatted(message);
	setFontScale(1.0f);

	// Between two games, the players want to know which numbers are hot and which never came.
	const auto stats = afterPause ? core::Statistics{} : m_currentEvent.getStats();
	if (!stats.pickCounts().empty() && stats.mostPickNb > 0) {
		ImGui::SetCursorPos({0, ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.05f});
		const float footer = ImGui::GetTextLineHeight() * 2.5f;
		const float height = std::max(ImGui::GetContentRegionAvail().y - footer, 0.0f);
		const float width = std::min(ImGui::GetContentRegionAvail().x, height * 10.0f / 9.0f * 1.6f);
		ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - width) * 0.5f);
		drawFrequencyGrid(stats.pickCounts(), {width, height});
		if (stats.lessPickNb == 0)
			ImGui::TextWrapped("Jamais sortis : %s", stats.lessPickStr().c_str());
		else
			ImGui::TextWrapped("Les moins sortis (%d fois) : %s", stats.lessPickNb, stats.lessPickStr().c_str());
		ImGui::TextWrapped("Les plus sortis (%d fois) : %s", stats.mostPickNb, stats.mostPickStr().c_str());
		return;
	}

	ImGui::SetCursorPos({0, ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.3f});
	if (ImGui::BeginChild("EndLogo", {0, 0}, ImGuiChildFlags_None)) {
		const float size = std::min(ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y);
		drawImage("logo_organizer",
				  {(ImGui::GetContentRegionAvail().x - size) * 0.5f, (ImGui::GetContentRegionAvail().y - size) * 0.5f},
				  {size, size});
	}
	ImGui::EndChild();
}

void DisplayView::renderEventPause() {
	auto round = m_currentEvent.getCurrentGameRound();
	if (m_previewMode) {
		round = m_currentEvent.getGameRound(static_cast<uint32_t>(m_previewRound));
	}
	renderTitle("Pause", {ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y * 0.05f / 0.05f}, 2.0f);
	drawImage("logo_organizer", {0, 0},
			  {ImGui::GetContentRegionAvail().x * 0.1f, ImGui::GetContentRegionAvail().x * 0.1f});
	drawImage("logo_organizer", {ImGui::GetContentRegionAvail().x * 0.9f, 0},
			  {ImGui::GetContentRegionAvail().x * 0.1f, ImGui::GetContentRegionAvail().x * 0.1f});

	// The question every table asks during a pause: when does it start again.
	if (const auto resumes = core::pauseResumesAt(*round, Application::getPauseLength()); resumes.has_value()) {
		ImGui::Spacing();
		const std::string text = std::format("Reprise vers {}", core::formatClockNoSecond(resumes.value()));
		const float scale = std::max(core::getSettings()->getValue("gui/title_scale", 4.0f) * 0.6f, 1.0f);
		ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - ImGui::CalcTextSize(text.c_str()).x * scale) * 0.5f);
		setFontScale(scale);
		ImGui::Text("%s", text.c_str());
		setFontScale(1.0f);
	}
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.1f);
	if (round->hasDiapo() && !m_diapoTried) {
		m_totalDiapoImages = loadSlideFolderImages(std::get<0>(round->getDiapo()));
		m_diapoTried = true;
	}
	// A slide show whose folder holds no image shows the message instead: a huge
	// « <no logo> » in front of the hall said nothing to anybody.
	if (round->hasDiapo() && m_totalDiapoImages > 0) {
		const auto timing = std::get<1>(round->getDiapo());
		// Change diapo if needed
		if (const auto now = core::clock::now();
			core::durationSeconds(now - m_diapoChanged) >= timing && m_totalDiapoImages > 0) {
			m_currentDiapoIndex = (m_currentDiapoIndex + 1) % m_totalDiapoImages;
			m_diapoChanged = now;
		}
		const std::string diapoTextureName = std::format("slide_{}", m_currentDiapoIndex);
		if (ImGui::BeginChild("DiapoLogo", {0, ImGui::GetContentRegionAvail().y * 0.95f}, ImGuiChildFlags_None)) {
			drawImage(diapoTextureName, {ImGui::GetContentRegionAvail().x * 0.1f, 0},
					  {ImGui::GetContentRegionAvail().x * 0.8f, ImGui::GetContentRegionAvail().y});
		}
		ImGui::EndChild();
	} else {
		ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.4f);
		const ImVec2 msgSize = ImGui::CalcTextSize("Une buvette est à votre disposition");
		const auto gui_settings = core::getSettings()->extract("gui");
		auto scale = gui_settings.getValue("title_scale", 4.0f);
		if (scale <= 0.0f) {
			scale = 1.0f;
		}
		ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - msgSize.x * scale) * 0.5f);
		setFontScale(scale);
		ImGui::Text("Une buvette est à votre disposition");
		setFontScale(1.0f);
	}
}

void DisplayView::renderEventEnd() const {
	if (m_previewMode)// nothing to render in preview mode
		return;
	renderTitle("Fin", {ImGui::GetContentRegionAvail().x, ImGui::GetContentRegionAvail().y * 0.3f / 0.05f}, 2.0f);

	ImGui::SameLine();
	drawImage("logo_event", {ImGui::GetContentRegionAvail().x * 0.9f, ImGui::GetCursorPosY()}, {100.0f, 100.0f});

	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + ImGui::GetContentRegionAvail().y * 0.2f);
	const ImVec2 msgSize = ImGui::CalcTextSize("Merci pour votre participation");
	ImGui::SetCursorPosX((ImGui::GetContentRegionAvail().x - msgSize.x) * 0.5f);
	ImGui::Text("Merci pour votre participation");
}

void DisplayView::applyCommonStyle() const {
	if (!m_customStyle) {
		return;
	}
	auto& style = ImGui::GetStyle();
	// The players' screen takes nothing of the control window's habillage: its numbers
	// are coloured cells, without the outline the habillage gives to every field, and its
	// layout keeps the spacing it was drawn for — a roomier habillage pushed its bottom
	// lines off the screen.
	style.FrameBorderSize = 0.0f;
	style.WindowPadding = {8.0f, 8.0f};
	style.ItemSpacing = {8.0f, 4.0f};
	style.ItemInnerSpacing = {4.0f, 4.0f};
	style.FramePadding = {4.0f, 3.0f};
	const auto gui_settings = core::getSettings()->extract("gui");
	const auto back = gui_settings.getValue("background_color", utils::imVec4ToVec4(style.Colors[ImGuiCol_WindowBg]));
	style.Colors[ImGuiCol_WindowBg] = utils::vec4ToImVec4(back);
	style.Colors[ImGuiCol_DockingEmptyBg] = utils::vec4ToImVec4(back);
	style.Colors[ImGuiCol_FrameBg] = utils::vec4ToImVec4(back);
	style.Colors[ImGuiCol_ChildBg] = utils::vec4ToImVec4(back);
	style.Colors[ImGuiCol_PopupBg] = utils::vec4ToImVec4(back);
	style.Colors[ImGuiCol_Text] =
			utils::vec4ToImVec4(gui_settings.getValue("text_color", utils::imVec4ToVec4(style.Colors[ImGuiCol_Text])));
}

}// namespace evl::gui::views
