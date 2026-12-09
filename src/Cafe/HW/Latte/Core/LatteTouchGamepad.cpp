#include "Cafe/HW/Latte/Core/LatteTouchGamepad.h"

#include "WindowSystem.h"
#include "imgui/imgui_extension.h"
#include "input/emulated/VPADController.h"

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

namespace LatteTouchGamepad
{
	namespace
	{
		constexpr uint32 kVirtualKeyBase = 0x7F000000;

		enum class Shape
		{
			kCircle,
			kRect
		};

		// controls that are moved and resized together by the layout editor
		enum Group : int
		{
			kGrpABXY,
			kGrpDpad,
			kGrpZL,
			kGrpL,
			kGrpR,
			kGrpZR,
			kGrpMinus,
			kGrpHome,
			kGrpPlus,
			kGrpStickL,
			kGrpStickR,
			kGrpCount
		};

		struct Button
		{
			uint32 vpad;
			const char* label;
			Shape shape;
			float cx, cy, r; // circle: center and radius. rect: center and half size (r = half height, width = 2.6 r)
			int group;
		};

		struct Stick
		{
			float cx, cy, r;
			uint32 up, down, left, right;
			int group = 0;
		};

		// the cross: one control for the four directions, a single finger can slide over it and press two directions
		// at once (diagonals), like the cross of wine-mobile-launcher. r: half of its width.
		struct Dpad
		{
			float cx, cy, r;
			uint32 up, down, left, right;
			int group = 0;
		};

		struct Layout
		{
			std::vector<Button> buttons;
			Dpad dpad{};
			Stick left{}, right{};
			float defCx[kGrpCount] = {}, defCy[kGrpCount] = {}; // default group centers
			float cx[kGrpCount] = {}, cy[kGrpCount] = {};		 // current group centers
			float extent[kGrpCount] = {};						 // current group radius (for hit tests in the editor)
		};

		// user changes of the layout. nx/ny: group center as a fraction of the window size (< 0: default position)
		struct GroupConfig
		{
			float nx = -1, ny = -1, scale = 1;
		};

		using B = VPADController;

		Layout MakeDefaultLayout(int w, int h)
		{
			const float u = (float)h; // everything scales with the height of the window
			Layout l;
			// ABXY, Wii U layout
			const float abxyX = w - 0.30f * u, abxyY = 0.28f * u, off = 0.15f * u, br = 0.075f * u;
			l.buttons.push_back({B::kButtonId_A, "A", Shape::kCircle, abxyX + off, abxyY, br, kGrpABXY});
			l.buttons.push_back({B::kButtonId_B, "B", Shape::kCircle, abxyX, abxyY + off, br, kGrpABXY});
			l.buttons.push_back({B::kButtonId_X, "X", Shape::kCircle, abxyX, abxyY - off, br, kGrpABXY});
			l.buttons.push_back({B::kButtonId_Y, "Y", Shape::kCircle, abxyX - off, abxyY, br, kGrpABXY});
			// D-pad
			l.dpad = {0.30f * u, 0.28f * u, off + br, B::kButtonId_Up, B::kButtonId_Down, B::kButtonId_Left, B::kButtonId_Right, kGrpDpad};
			// shoulders
			const float sr = 0.04f * u, sy = 0.05f * u;
			l.buttons.push_back({B::kButtonId_ZL, "ZL", Shape::kRect, 0.14f * u, sy, sr, kGrpZL});
			l.buttons.push_back({B::kButtonId_L, "L", Shape::kRect, 0.36f * u, sy, sr, kGrpL});
			l.buttons.push_back({B::kButtonId_R, "R", Shape::kRect, w - 0.36f * u, sy, sr, kGrpR});
			l.buttons.push_back({B::kButtonId_ZR, "ZR", Shape::kRect, w - 0.14f * u, sy, sr, kGrpZR});
			// menu buttons
			const float mr = 0.035f * u, my = 0.94f * u;
			l.buttons.push_back({B::kButtonId_Minus, "-", Shape::kRect, w / 2.0f - 0.2f * u, my, mr, kGrpMinus});
			l.buttons.push_back({B::kButtonId_Home, "H", Shape::kRect, w / 2.0f, my, mr, kGrpHome});
			l.buttons.push_back({B::kButtonId_Plus, "+", Shape::kRect, w / 2.0f + 0.2f * u, my, mr, kGrpPlus});
			// sticks
			l.left = {0.30f * u, 0.74f * u, 0.15f * u, B::kButtonId_StickL_Up, B::kButtonId_StickL_Down, B::kButtonId_StickL_Left, B::kButtonId_StickL_Right, kGrpStickL};
			l.right = {w - 0.30f * u, 0.74f * u, 0.15f * u, B::kButtonId_StickR_Up, B::kButtonId_StickR_Down, B::kButtonId_StickR_Left, B::kButtonId_StickR_Right, kGrpStickR};
			// default centers and sizes of the groups
			for (int g = 0; g < kGrpCount; g++)
			{
				float sx = 0, sy2 = 0;
				int n = 0;
				if (g == kGrpStickL || g == kGrpStickR)
				{
					const Stick& st = g == kGrpStickL ? l.left : l.right;
					l.defCx[g] = st.cx;
					l.defCy[g] = st.cy;
					continue;
				}
				if (g == kGrpDpad)
				{
					l.defCx[g] = l.dpad.cx;
					l.defCy[g] = l.dpad.cy;
					continue;
				}
				for (const auto& b : l.buttons)
					if (b.group == g)
					{
						sx += b.cx;
						sy2 += b.cy;
						n++;
					}
				l.defCx[g] = n ? sx / n : 0;
				l.defCy[g] = n ? sy2 / n : 0;
			}
			return l;
		}

		float GroupMemberExtent(const Button& b)
		{
			return b.shape == Shape::kCircle ? b.r : b.r * 1.3f;
		}

		GroupConfig s_groups[kGrpCount];

		// default layout + the changes made with the editor
		Layout MakeLayout(int w, int h)
		{
			Layout l = MakeDefaultLayout(w, h);
			for (int g = 0; g < kGrpCount; g++)
			{
				const GroupConfig& cfg = s_groups[g];
				l.cx[g] = cfg.nx >= 0 ? cfg.nx * w : l.defCx[g];
				l.cy[g] = cfg.ny >= 0 ? cfg.ny * h : l.defCy[g];
				l.extent[g] = 0;
			}
			for (auto& b : l.buttons)
			{
				const GroupConfig& cfg = s_groups[b.group];
				const float dx = b.cx - l.defCx[b.group], dy = b.cy - l.defCy[b.group];
				b.cx = l.cx[b.group] + dx * cfg.scale;
				b.cy = l.cy[b.group] + dy * cfg.scale;
				b.r *= cfg.scale;
				l.extent[b.group] = std::max(l.extent[b.group], std::hypot(dx * cfg.scale, dy * cfg.scale) + GroupMemberExtent(b));
			}
			{
				const GroupConfig& cfg = s_groups[kGrpDpad];
				l.dpad.cx = l.cx[kGrpDpad];
				l.dpad.cy = l.cy[kGrpDpad];
				l.dpad.r *= cfg.scale;
				l.extent[kGrpDpad] = l.dpad.r;
			}
			for (Stick* st : {&l.left, &l.right})
			{
				const GroupConfig& cfg = s_groups[st->group];
				st->cx = l.cx[st->group];
				st->cy = l.cy[st->group];
				st->r *= cfg.scale;
				l.extent[st->group] = st->r;
			}
			return l;
		}

		bool Hit(const Button& b, float x, float y)
		{
			if (b.shape == Shape::kCircle)
			{
				// the face buttons are close to each other: their hit zones overlap, so that one finger placed
				// between two of them presses both (A+B, B+Y...)
				const float k = b.group == kGrpABXY ? 1.6f : 1.25f;
				const float dx = x - b.cx, dy = y - b.cy;
				return dx * dx + dy * dy <= (b.r * k) * (b.r * k);
			}
			return std::fabs(x - b.cx) <= b.r * 1.3f * 1.25f && std::fabs(y - b.cy) <= b.r * 1.25f;
		}

		// what a touch point controls: a button index, a stick (-1 left, -2 right) or nothing
		enum : int
		{
			kOwnerButtons = -5, // a finger on the buttons: it presses whatever is under it, wherever it slides
			kOwnerDpad = -4,
			kOwnerScreen = -3,
			kOwnerStickRight = -2,
			kOwnerStickLeft = -1
		};

		std::mutex s_mutex;
		bool s_enabled = false;
		float s_opacity = 0.5f;
		std::map<int, int> s_owners; // touch id -> owner
		std::map<uint32, bool> s_pressed; // vpad button id -> pressed
		float s_leftOffset[2] = {0, 0}, s_rightOffset[2] = {0, 0}; // stick knob offsets in pixels
		int s_layoutW = 0, s_layoutH = 0;
		Layout s_layout;

		// layout editor
		bool s_editing = false;
		int s_selected = -1;
		std::string s_layoutPath;
		struct Drag
		{
			int group; // >= 0: group being moved, < 0: toolbar button (-1 - index)
			float offX, offY;
		};
		std::map<int, Drag> s_drags;
		enum ToolbarItem : int
		{
			kToolSmaller,
			kToolBigger,
			kToolReset,
			kToolDone,
			kToolCount
		};
		const char* const kToolLabels[kToolCount] = {"-", "+", "Reset", "Done"};

		void SaveLayoutFile()
		{
			if (s_layoutPath.empty())
				return;
			std::ofstream f(s_layoutPath, std::ios::trunc);
			if (!f)
				return;
			for (int g = 0; g < kGrpCount; g++)
				f << g << ' ' << s_groups[g].nx << ' ' << s_groups[g].ny << ' ' << s_groups[g].scale << '\n';
		}

		void LoadLayoutFile()
		{
			for (auto& g : s_groups)
				g = GroupConfig{};
			std::ifstream f(s_layoutPath);
			std::string line;
			while (f && std::getline(f, line))
			{
				std::istringstream in(line);
				int g;
				float nx, ny, scale;
				if (!(in >> g >> nx >> ny >> scale) || g < 0 || g >= kGrpCount)
					continue;
				s_groups[g].nx = nx;
				s_groups[g].ny = ny;
				s_groups[g].scale = std::clamp(scale, 0.5f, 2.0f);
			}
			s_layoutW = 0;
		}

		void EnsureLayout(int width, int height)
		{
			if (width != s_layoutW || height != s_layoutH)
			{
				s_layout = MakeLayout(width, height);
				s_layoutW = width;
				s_layoutH = height;
			}
		}

		struct Rect
		{
			float x0, y0, x1, y1;
		};

		Rect ToolbarRect(int index, int w, int h)
		{
			const float u = (float)h;
			const float widths[kToolCount] = {0.12f * u, 0.12f * u, 0.22f * u, 0.22f * u};
			const float gap = 0.02f * u, bh = 0.09f * u;
			float total = gap * (kToolCount - 1);
			for (float x : widths)
				total += x;
			float x = w / 2.0f - total / 2.0f;
			for (int i = 0; i < index; i++)
				x += widths[i] + gap;
			return {x, 0.5f * u - bh / 2, x + widths[index], 0.5f * u + bh / 2};
		}

		int ToolbarHit(float x, float y, int w, int h)
		{
			for (int i = 0; i < kToolCount; i++)
			{
				const Rect r = ToolbarRect(i, w, h);
				if (x >= r.x0 && x <= r.x1 && y >= r.y0 && y <= r.y1)
					return i;
			}
			return -1;
		}

		int GroupHit(const Layout& l, float x, float y)
		{
			int best = -1;
			float bestDist = 1e9f;
			for (int g = 0; g < kGrpCount; g++)
			{
				const float d = std::hypot(x - l.cx[g], y - l.cy[g]);
				if (d <= l.extent[g] * 1.15f && d < bestDist)
				{
					best = g;
					bestDist = d;
				}
			}
			return best;
		}

		void SetPressed(uint32 vpad, bool pressed)
		{
			auto& state = s_pressed[vpad];
			if (state == pressed)
				return;
			state = pressed;
			WindowSystem::GetWindowInfo().set_keystate(kVirtualKeyBase + vpad, pressed);
		}

		void ReleaseAll()
		{
			for (auto& [vpad, state] : s_pressed)
			{
				if (state)
					WindowSystem::GetWindowInfo().set_keystate(kVirtualKeyBase + vpad, false);
				state = false;
			}
			s_owners.clear();
			s_leftOffset[0] = s_leftOffset[1] = s_rightOffset[0] = s_rightOffset[1] = 0;
		}

		void ApplyStick(const Stick& s, float x, float y, float* offset)
		{
			float dx = x - s.cx, dy = y - s.cy;
			const float len = std::sqrt(dx * dx + dy * dy);
			if (len > s.r)
			{
				dx *= s.r / len;
				dy *= s.r / len;
			}
			offset[0] = dx;
			offset[1] = dy;
			const float t = 0.35f * s.r;
			SetPressed(s.up, dy < -t);
			SetPressed(s.down, dy > t);
			SetPressed(s.left, dx < -t);
			SetPressed(s.right, dx > t);
		}

		// Fractions of the width of the cross: nothing near the center, then eight sectors (four directions and four
		// diagonals pressed with one finger).
		void ApplyDpad(const Dpad& d, float x, float y)
		{
			const float dx = (x - d.cx) / (2.0f * d.r), dy = (y - d.cy) / (2.0f * d.r);
			bool up = false, down = false, left = false, right = false;
			if (std::hypot(dx, dy) > 0.12f)
			{
				// eight sectors of 45 degrees: a direction counts when its axis is past 0.17 and not much smaller than
				// the other one (tan 22.5 = 0.414), so the diagonals are as wide as the four directions
				const float ax = std::fabs(dx), ay = std::fabs(dy);
				if (ax > 0.17f && ax >= 0.414f * ay)
				{
					left = dx < 0;
					right = dx > 0;
				}
				if (ay > 0.17f && ay >= 0.414f * ax)
				{
					up = dy < 0;
					down = dy > 0;
				}
			}
			SetPressed(d.up, up);
			SetPressed(d.down, down);
			SetPressed(d.left, left);
			SetPressed(d.right, right);
		}

		void ReleaseDpad(const Dpad& d)
		{
			SetPressed(d.up, false);
			SetPressed(d.down, false);
			SetPressed(d.left, false);
			SetPressed(d.right, false);
		}

		void ReleaseStick(const Stick& s, float* offset)
		{
			offset[0] = offset[1] = 0;
			SetPressed(s.up, false);
			SetPressed(s.down, false);
			SetPressed(s.left, false);
			SetPressed(s.right, false);
		}
	} // namespace

	void SetLayoutPath(const std::string& path)
	{
		std::lock_guard lock(s_mutex);
		s_layoutPath = path;
		LoadLayoutFile();
	}

	void SetEditing(bool editing)
	{
		std::lock_guard lock(s_mutex);
		if (s_editing == editing)
			return;
		ReleaseAll();
		s_editing = editing;
		s_selected = -1;
		s_drags.clear();
		if (!editing)
			SaveLayoutFile();
	}

	bool IsEditing()
	{
		std::lock_guard lock(s_mutex);
		return s_editing;
	}

	void SetEnabled(bool enabled)
	{
		std::lock_guard lock(s_mutex);
		if (s_enabled && !enabled)
			ReleaseAll();
		s_enabled = enabled;
	}

	bool IsEnabled()
	{
		std::lock_guard lock(s_mutex);
		return s_enabled;
	}

	void SetOpacity(float opacity)
	{
		std::lock_guard lock(s_mutex);
		s_opacity = std::clamp(opacity, 0.1f, 1.0f);
	}

	const std::vector<KeyMapping>& GetKeyMappings()
	{
		static const std::vector<KeyMapping> mappings = [] {
			std::vector<KeyMapping> m;
			for (uint32 id : {B::kButtonId_A, B::kButtonId_B, B::kButtonId_X, B::kButtonId_Y, B::kButtonId_L, B::kButtonId_R, B::kButtonId_ZL,
							  B::kButtonId_ZR, B::kButtonId_Plus, B::kButtonId_Minus, B::kButtonId_Up, B::kButtonId_Down, B::kButtonId_Left,
							  B::kButtonId_Right, B::kButtonId_Home, B::kButtonId_StickL_Up, B::kButtonId_StickL_Down, B::kButtonId_StickL_Left,
							  B::kButtonId_StickL_Right, B::kButtonId_StickR_Up, B::kButtonId_StickR_Down, B::kButtonId_StickR_Left,
							  B::kButtonId_StickR_Right})
				m.push_back({id, kVirtualKeyBase + id});
			return m;
		}();
		return mappings;
	}

	void UpdateTouches(const std::vector<TouchPoint>& points, int width, int height, bool& screenDown, TouchPoint& screenPoint)
	{
		std::lock_guard lock(s_mutex);
		screenDown = false;
		if (!s_enabled || width <= 0 || height <= 0)
		{
			// plain touch screen: follow the first point
			for (const auto& p : points)
			{
				if (p.down)
				{
					screenDown = true;
					screenPoint = p;
					break;
				}
			}
			return;
		}
		EnsureLayout(width, height);
		if (s_editing)
		{
			std::map<int, bool> seenEdit;
			for (const auto& p : points)
			{
				if (!p.down)
					continue;
				seenEdit[p.id] = true;
				auto it = s_drags.find(p.id);
				if (it == s_drags.end())
				{
					// a new finger: toolbar button, control to move, or nothing
					Drag drag{-100, 0, 0};
					const int tool = ToolbarHit(p.x, p.y, width, height);
					if (tool >= 0)
					{
						drag.group = -1 - tool;
						GroupConfig* sel = s_selected >= 0 ? &s_groups[s_selected] : nullptr;
						if (tool == kToolSmaller && sel)
							sel->scale = std::clamp(sel->scale / 1.1f, 0.5f, 2.0f);
						else if (tool == kToolBigger && sel)
							sel->scale = std::clamp(sel->scale * 1.1f, 0.5f, 2.0f);
						else if (tool == kToolReset)
						{
							for (auto& g : s_groups)
								g = GroupConfig{};
							SaveLayoutFile();
						}
						else if (tool == kToolDone)
						{
							s_layoutW = 0;
							s_editing = false;
							s_selected = -1;
							s_drags.clear();
							SaveLayoutFile();
							return;
						}
						s_layoutW = 0;
						EnsureLayout(width, height);
					}
					else
					{
						const int g = GroupHit(s_layout, p.x, p.y);
						if (g >= 0)
						{
							s_selected = g;
							drag.group = g;
							drag.offX = p.x - s_layout.cx[g];
							drag.offY = p.y - s_layout.cy[g];
						}
					}
					it = s_drags.emplace(p.id, drag).first;
				}
				const Drag& drag = it->second;
				if (drag.group >= 0)
				{
					const float cx = std::clamp(p.x - drag.offX, 0.0f, (float)width);
					const float cy = std::clamp(p.y - drag.offY, 0.0f, (float)height);
					s_groups[drag.group].nx = cx / width;
					s_groups[drag.group].ny = cy / height;
					s_layoutW = 0;
					EnsureLayout(width, height);
				}
			}
			for (auto it = s_drags.begin(); it != s_drags.end();)
			{
				if (!seenEdit.count(it->first))
				{
					if (it->second.group >= 0)
						SaveLayoutFile(); // a control was moved
					it = s_drags.erase(it);
				}
				else
					++it;
			}
			return;
		}
		const Layout& layout = s_layout;

		std::map<int, bool> seen;
		bool buttonDown[64] = {};
		bool leftHeld = false, rightHeld = false, dpadHeld = false;
		for (const auto& p : points)
		{
			if (!p.down)
				continue;
			seen[p.id] = true;
			auto it = s_owners.find(p.id);
			if (it == s_owners.end())
			{
				int owner = kOwnerScreen;
				const float dl = std::hypot(p.x - layout.left.cx, p.y - layout.left.cy);
				const float dr = std::hypot(p.x - layout.right.cx, p.y - layout.right.cy);
				if (dl <= layout.left.r * 1.4f)
					owner = kOwnerStickLeft;
				else if (dr <= layout.right.r * 1.4f)
					owner = kOwnerStickRight;
				else if (std::fabs(p.x - layout.dpad.cx) <= layout.dpad.r * 1.2f && std::fabs(p.y - layout.dpad.cy) <= layout.dpad.r * 1.2f)
					owner = kOwnerDpad;
				else
				{
					for (const auto& b : layout.buttons)
					{
						if (Hit(b, p.x, p.y))
						{
							owner = kOwnerButtons;
							break;
						}
					}
				}
				it = s_owners.emplace(p.id, owner).first;
			}
			const int owner = it->second;
			if (owner == kOwnerStickLeft)
			{
				ApplyStick(layout.left, p.x, p.y, s_leftOffset);
				leftHeld = true;
			}
			else if (owner == kOwnerStickRight)
			{
				ApplyStick(layout.right, p.x, p.y, s_rightOffset);
				rightHeld = true;
			}
			else if (owner == kOwnerDpad)
			{
				ApplyDpad(layout.dpad, p.x, p.y);
				dpadHeld = true;
			}
			else if (owner == kOwnerButtons)
			{
				// evaluated at every move, not only where the finger came down: sliding from a button to the next
				// one releases the first and presses the second, and a finger between two presses both
				for (size_t i = 0; i < layout.buttons.size() && i < 64; i++)
				{
					if (Hit(layout.buttons[i], p.x, p.y))
						buttonDown[i] = true;
				}
			}
			else if (!screenDown)
			{
				screenDown = true;
				screenPoint = p;
			}
		}
		// forget the points that are gone
		for (auto it = s_owners.begin(); it != s_owners.end();)
		{
			if (!seen.count(it->first))
				it = s_owners.erase(it);
			else
				++it;
		}
		for (size_t i = 0; i < layout.buttons.size() && i < 64; i++)
			SetPressed(layout.buttons[i].vpad, buttonDown[i]);
		if (!dpadHeld)
			ReleaseDpad(layout.dpad);
		if (!leftHeld)
			ReleaseStick(layout.left, s_leftOffset);
		if (!rightHeld)
			ReleaseStick(layout.right, s_rightOffset);
	}

	void Render(int width, int height)
	{
		std::lock_guard lock(s_mutex);
		if (!s_enabled || width <= 0 || height <= 0)
			return;
		EnsureLayout(width, height);
		const Layout& layout = s_layout;
		ImDrawList* draw = ImGui::GetForegroundDrawList();
		const int alpha = (int)(255.0f * s_opacity);
		const ImU32 outline = IM_COL32(255, 255, 255, alpha);
		const ImU32 fillIdle = IM_COL32(0, 0, 0, alpha / 2);
		const ImU32 fillDown = IM_COL32(255, 255, 255, alpha / 2);
		const float thickness = std::max(2.0f, 0.006f * height);
		ImFont* font = ImGui_GetFont((float)(int)std::clamp(0.045f * height, 12.0f, 64.0f));

		auto drawLabel = [&](const char* text, float cx, float cy) {
			if (!font)
				return;
			ImGui::PushFont(font);
			const ImVec2 ts = ImGui::CalcTextSize(text);
			draw->AddText(ImVec2(cx - ts.x / 2, cy - ts.y / 2), outline, text);
			ImGui::PopFont();
		};

		for (const auto& b : layout.buttons)
		{
			const bool down = s_pressed.count(b.vpad) && s_pressed.at(b.vpad);
			if (b.shape == Shape::kCircle)
			{
				draw->AddCircleFilled(ImVec2(b.cx, b.cy), b.r, down ? fillDown : fillIdle, 32);
				draw->AddCircle(ImVec2(b.cx, b.cy), b.r, outline, 32, thickness);
			}
			else
			{
				const ImVec2 a(b.cx - b.r * 1.3f, b.cy - b.r), c(b.cx + b.r * 1.3f, b.cy + b.r);
				draw->AddRectFilled(a, c, down ? fillDown : fillIdle, b.r * 0.4f);
				draw->AddRect(a, c, outline, b.r * 0.4f, 0, thickness);
			}
			drawLabel(b.label, b.cx, b.cy);
		}
		{
			// the cross: two bars, the pressed directions filled, one outline around the whole shape
			const Dpad& d = layout.dpad;
			const float arm = d.r * 0.38f; // half thickness of a bar
			auto isDown = [&](uint32 vpad) { return s_pressed.count(vpad) && s_pressed.at(vpad); };
			draw->AddRectFilled(ImVec2(d.cx - d.r, d.cy - arm), ImVec2(d.cx + d.r, d.cy + arm), fillIdle, arm * 0.5f);
			draw->AddRectFilled(ImVec2(d.cx - arm, d.cy - d.r), ImVec2(d.cx + arm, d.cy + d.r), fillIdle, arm * 0.5f);
			if (isDown(d.up))
				draw->AddRectFilled(ImVec2(d.cx - arm, d.cy - d.r), ImVec2(d.cx + arm, d.cy), fillDown, arm * 0.5f);
			if (isDown(d.down))
				draw->AddRectFilled(ImVec2(d.cx - arm, d.cy), ImVec2(d.cx + arm, d.cy + d.r), fillDown, arm * 0.5f);
			if (isDown(d.left))
				draw->AddRectFilled(ImVec2(d.cx - d.r, d.cy - arm), ImVec2(d.cx, d.cy + arm), fillDown, arm * 0.5f);
			if (isDown(d.right))
				draw->AddRectFilled(ImVec2(d.cx, d.cy - arm), ImVec2(d.cx + d.r, d.cy + arm), fillDown, arm * 0.5f);
			const ImVec2 outlinePoints[12] = {
				{d.cx - arm, d.cy - d.r}, {d.cx + arm, d.cy - d.r}, {d.cx + arm, d.cy - arm}, {d.cx + d.r, d.cy - arm},
				{d.cx + d.r, d.cy + arm}, {d.cx + arm, d.cy + arm}, {d.cx + arm, d.cy + d.r}, {d.cx - arm, d.cy + d.r},
				{d.cx - arm, d.cy + arm}, {d.cx - d.r, d.cy + arm}, {d.cx - d.r, d.cy - arm}, {d.cx - arm, d.cy - arm}};
			draw->AddPolyline(outlinePoints, 12, outline, ImDrawFlags_Closed, thickness);
		}
		auto drawStick = [&](const Stick& s, const float* offset) {
			draw->AddCircleFilled(ImVec2(s.cx, s.cy), s.r, fillIdle, 48);
			draw->AddCircle(ImVec2(s.cx, s.cy), s.r, outline, 48, thickness);
			draw->AddCircleFilled(ImVec2(s.cx + offset[0], s.cy + offset[1]), s.r * 0.45f, fillDown, 32);
			draw->AddCircle(ImVec2(s.cx + offset[0], s.cy + offset[1]), s.r * 0.45f, outline, 32, thickness);
		};
		drawStick(layout.left, s_leftOffset);
		drawStick(layout.right, s_rightOffset);

		if (s_editing)
		{
			const ImU32 selectedColor = IM_COL32(255, 210, 0, 255);
			if (s_selected >= 0)
				draw->AddCircle(ImVec2(layout.cx[s_selected], layout.cy[s_selected]), layout.extent[s_selected] * 1.15f, selectedColor, 64,
								thickness * 1.5f);
			for (int i = 0; i < kToolCount; i++)
			{
				const Rect r = ToolbarRect(i, width, height);
				draw->AddRectFilled(ImVec2(r.x0, r.y0), ImVec2(r.x1, r.y1), IM_COL32(0, 0, 0, 200), 0.02f * height);
				draw->AddRect(ImVec2(r.x0, r.y0), ImVec2(r.x1, r.y1), selectedColor, 0.02f * height, 0, thickness);
				drawLabel(kToolLabels[i], (r.x0 + r.x1) / 2, (r.y0 + r.y1) / 2);
			}
			drawLabel("Drag a control to move it, tap it then - / + to resize", width / 2.0f, 0.38f * height);
		}
	}
} // namespace LatteTouchGamepad
