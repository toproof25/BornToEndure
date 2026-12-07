/**
 * @file GameQADashboardStyle.h
 * @brief 게임 시스템에 의존하지 않는 QA ImGui 스타일 및 공통 렌더링 요소입니다.
 */
#pragma once

#include "GameQATestTypes.h"
#include "imgui.h"

// 공통 QA 패널 전용 색상 및 여백. 전역 ImGui 스타일은 변경하지 않습니다.
namespace GameQA::Dashboard
{
	inline const ImVec4 Window(0.063f, 0.075f, 0.098f, 1.f);
	inline const ImVec4 Surface(0.106f, 0.125f, 0.165f, 1.f);
	inline const ImVec4 Alternate(0.125f, 0.149f, 0.188f, 1.f);
	inline const ImVec4 Border(0.188f, 0.216f, 0.267f, 1.f);
	inline const ImVec4 Text(0.886f, 0.910f, 0.941f, 1.f);
	inline const ImVec4 Muted(0.580f, 0.639f, 0.722f, 1.f);
	inline const ImVec4 Disabled(0.392f, 0.455f, 0.545f, 1.f);
	inline const ImVec4 Primary(0.145f, 0.388f, 0.922f, 1.f);
	inline const ImVec4 Hover(0.161f, 0.208f, 0.282f, 1.f);
	inline const ImVec4 Selected(0.157f, 0.231f, 0.329f, 1.f);
	inline const ImVec4 Passed(0.290f, 0.871f, 0.502f, 1.f);
	inline const ImVec4 Failed(0.973f, 0.443f, 0.443f, 1.f);
	inline const ImVec4 Running(0.376f, 0.647f, 0.980f, 1.f);
	inline const ImVec4 Preparing(0.220f, 0.741f, 0.973f, 1.f);
	inline const ImVec4 TimedOut(0.984f, 0.573f, 0.235f, 1.f);
	inline const ImVec4 Aborted(0.984f, 0.749f, 0.141f, 1.f);
	inline const ImVec4 Skipped(0.655f, 0.545f, 0.980f, 1.f);

	// 폰트 크기를 기준으로 여백과 행 높이를 확장합니다. 전역 FontScale은 건드리지 않습니다.
	inline float Scale(float Value)
	{
		return Value * FMath::Max(1.f, ImGui::GetFontSize() / 16.f);
	}

	class FScopedStyle
	{
	public:
		FScopedStyle()
		{
			Var(ImGuiStyleVar_WindowPadding, ImVec2(Scale(12.f), Scale(10.f)));
			Var(ImGuiStyleVar_FramePadding, ImVec2(Scale(10.f), Scale(5.f)));
			Var(ImGuiStyleVar_ItemSpacing, ImVec2(Scale(8.f), Scale(6.f)));
			Var(ImGuiStyleVar_ItemInnerSpacing, ImVec2(Scale(6.f), Scale(3.f)));
			Var(ImGuiStyleVar_CellPadding, ImVec2(Scale(9.f), Scale(5.f)));
			Var(ImGuiStyleVar_WindowRounding, Scale(8.f));
			Var(ImGuiStyleVar_ChildRounding, Scale(6.f));
			Var(ImGuiStyleVar_FrameRounding, Scale(4.f));
			Var(ImGuiStyleVar_GrabRounding, Scale(4.f));
			Var(ImGuiStyleVar_ScrollbarRounding, Scale(6.f));
			Var(ImGuiStyleVar_ScrollbarSize, Scale(12.f));
			Var(ImGuiStyleVar_WindowBorderSize, 1.f);
			Var(ImGuiStyleVar_ChildBorderSize, 1.f);
			Var(ImGuiStyleVar_FrameBorderSize, 0.f);
			Var(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.f, 0.5f));
			Var(ImGuiStyleVar_ButtonTextAlign, ImVec2(0.5f, 0.5f));
			Color(ImGuiCol_Text, Text);
			Color(ImGuiCol_TextDisabled, Disabled);
			Color(ImGuiCol_WindowBg, Window);
			Color(ImGuiCol_ChildBg, Surface);
			Color(ImGuiCol_PopupBg, Surface);
			Color(ImGuiCol_Border, Border);
			Color(ImGuiCol_TitleBg, Surface);
			Color(ImGuiCol_TitleBgActive, Surface);
			Color(ImGuiCol_TitleBgCollapsed, Surface);
			Color(ImGuiCol_FrameBg, Surface);
			Color(ImGuiCol_FrameBgHovered, Hover);
			Color(ImGuiCol_FrameBgActive, Selected);
			Color(ImGuiCol_Button, Alternate);
			Color(ImGuiCol_ButtonHovered, Hover);
			Color(ImGuiCol_ButtonActive, Selected);
			Color(ImGuiCol_Header, Selected);
			Color(ImGuiCol_HeaderHovered, Hover);
			Color(ImGuiCol_HeaderActive, Selected);
			Color(ImGuiCol_Separator, Border);
			Color(ImGuiCol_TableHeaderBg, Alternate);
			Color(ImGuiCol_TableBorderStrong, Border);
			Color(ImGuiCol_TableBorderLight, Border);
			Color(ImGuiCol_TableRowBg, Window);
			Color(ImGuiCol_TableRowBgAlt, Surface);
			Color(ImGuiCol_ScrollbarBg, Window);
			Color(ImGuiCol_ScrollbarGrab, Border);
			Color(ImGuiCol_ScrollbarGrabHovered, Hover);
			Color(ImGuiCol_ScrollbarGrabActive, Selected);
			Color(ImGuiCol_CheckMark, Running);
			Color(ImGuiCol_SliderGrab, Running);
			Color(ImGuiCol_PlotHistogram, Primary);
		}

		~FScopedStyle()
		{
			ImGui::PopStyleColor(ColorCount);
			ImGui::PopStyleVar(VarCount);
		}

		FScopedStyle(const FScopedStyle&) = delete;
		FScopedStyle& operator=(const FScopedStyle&) = delete;

	private:
		void Var(ImGuiStyleVar Index, float Value) { ImGui::PushStyleVar(Index, Value); ++VarCount; }
		void Var(ImGuiStyleVar Index, const ImVec2& Value) { ImGui::PushStyleVar(Index, Value); ++VarCount; }
		void Color(ImGuiCol Index, const ImVec4& Value) { ImGui::PushStyleColor(Index, Value); ++ColorCount; }
		int32 ColorCount = 0;
		int32 VarCount = 0;
	};

	inline void MutedText(const char* Value)
	{
		ImGui::TextColored(Muted, "%s", Value);
	}

	inline void Tooltip(const char* Value)
	{
		if (ImGui::IsItemHovered())
		{
			ImGui::BeginTooltip();
			ImGui::PushTextWrapPos(ImGui::GetFontSize() * 35.f);
			ImGui::TextUnformatted(Value);
			ImGui::PopTextWrapPos();
			ImGui::EndTooltip();
		}
	}

	// 버튼이 현재 행에 들어가지 않으면 다음 행에서 시작합니다.
	inline bool ActionButton(const char* Label, bool bEnabled, bool bContinueRow, const ImVec4& Background)
	{
		const float Width = ImGui::CalcTextSize(Label).x + ImGui::GetStyle().FramePadding.x * 2.f;
		if (bContinueRow && ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + Width
			<= ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x)
		{
			ImGui::SameLine();
		}
		ImGui::PushStyleColor(ImGuiCol_Button, Background);
		ImGui::BeginDisabled(!bEnabled);
		const bool bPressed = ImGui::Button(Label, ImVec2(Width, FMath::Max(Scale(30.f), ImGui::GetFrameHeight())));
		ImGui::EndDisabled();
		ImGui::PopStyleColor();
		return bPressed;
	}

	inline void LabeledText(const char* Label, const char* Value)
	{
		MutedText(Label);
		ImGui::TextWrapped("%s", Value);
	}

	inline ImVec4 GetStatusColor(EGameQATestState State)
	{
		switch (State)
		{
		case EGameQATestState::Passed: return Passed;
		case EGameQATestState::Failed: return Failed;
		case EGameQATestState::TimedOut: return TimedOut;
		case EGameQATestState::Aborted: return Aborted;
		case EGameQATestState::Skipped: return Skipped;
		case EGameQATestState::Preparing: return Preparing;
		case EGameQATestState::Waiting: return Muted;
		case EGameQATestState::Unknown: return Aborted;
		default: return Running;
		}
	}
}
