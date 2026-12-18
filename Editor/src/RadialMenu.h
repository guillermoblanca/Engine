#pragma once
// T271 (MODO_COLONIA §4.2, C1-b): the colony's selection of several people and its right-click radial menu. The state lives here; the code is
// EditorApp's (RadialMenu.cpp). Only the god's screen of the colony has them (EditorApp::ColonyScreen): never the editor, never the player's game.
// The radial only queues `game order`, `game designate`, `game site`, `director ...` and `observer ...` commands, as every button of the game does;
// `colony select` and `colony radial` drive the same code without a mouse (the tests and the captures).
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <map>
#include <set>
#include <string>
#include <utility>
#include <vector>

namespace GB::Editor
{
	// One bubble of the radial: an id (the console's word), the icon of the atlas, its short label (English: Lang translates it), and the commands it
	// queues. A bubble that applies but cannot be used now is Off, with why (English, translated) in its tooltip.
	struct RadialOption
	{
		std::string Id, Icon, Label, Tip;
		std::vector<std::string> Commands;
		bool Off = false;
		std::string Why;
		// the people selected who cannot take the order now (C-3: too hungry, thirsty, tired or low; fighting, fleeing, away), with why (English:
		// a line of the clan's log, es.json's phrases translate it); when nobody of the selection can, the bubble is Off
		std::vector<std::pair<std::string, std::string>> Unfit;
		bool Arrow = false;          // drawn with a small arrow over its icon (the priorities: Up, or down when Down)
		bool Down = false;
	};

	// What the radial was opened over: the ground (a point), a resource node, a person of the player's clan, a person of another clan, an animal,
	// a site of the player's clan or a building (a finished one, or another clan's site).
	struct RadialTarget
	{
		enum class Kind { None, Ground, Node, Own, Stranger, Animal, Site, Building };
		Kind What = Kind::None;
		std::string Name;            // the scene's name ("" on the ground)
		glm::vec3 At{ 0.0f };        // where it stands (the menu's centre is drawn over it)
	};

	struct ColonyUiState
	{
		std::vector<std::string> Selection;   // the people of the player's clan selected (click, Shift+click, a drag's box): `sel` of `game order`
		// a left drag over the view draws a box (the camera does not turn meanwhile: Alt+drag still turns it)
		bool Boxing = false;
		glm::vec2 BoxFrom{ 0.0f }, BoxTo{ 0.0f };
		// the right button: where it went down (a click opens the radial, a drag pans the camera)
		bool RightDown = false;
		glm::vec2 RightAt{ 0.0f };
		// the radial open now (Open false: none) and the bubble a script holds hovered (`colony radial hover <id>`, for the captures)
		bool Open = false;
		RadialTarget Target;
		std::string Hover;
		// the cut orders of the player's clan already told as news (ColonyOrders::Notices: the last 32, oldest first; the key of the newest told) and
		// the news made of them (English lines of the clan's log, with the real time they came)
		std::string NoticeKey;
		struct Note { std::string Text; double At = 0.0; };
		std::vector<Note> Notes;
		// T308 (ColonyTabs.cpp): the panel open over the god's bar ("work", "stock"; "": none), the categories unfolded into their jobs in the Work
		// table, the thing and the number a new stock goal is being made of, and where the panel was drawn
		std::string Tab;
		std::set<std::string> Unfolded;
		// T427: the folded parts of the person's card ("family", "memories", "genes") a script opens or closes on the next frame (`colony card ...`)
		std::map<std::string, bool> CardFold;
		std::string StockPick;
		int StockCount = 5;
		bool OpenPicker = false;   // `colony stock picker`: the picker of things opens on the next frame, as its click opens it
		struct Box { float X0 = 0.0f, Y0 = 0.0f, X1 = 0.0f, Y1 = 0.0f; };
		Box TabBox;
		// T281 (ColonyZones.cpp): the tool Field, in the tab "field": the perimeter of a new farm zone drawn point by point on the ground, then its
		// crop and plan; or a zone of the clan chosen to change. The clicks and keys only queue `colony zone ...`, which the scripts use as well.
		struct ZoneTool
		{
			bool Painting = false;            // a left click on the ground puts a point
			bool Closed = false;              // the perimeter is closed: its crop and plan are chosen, then confirmed
			std::vector<glm::vec2> Points;    // x, z
			std::string Crop;                 // "" = auto (the clan chooses)
			std::string Plan = "sow";         // sow, harvest, fallow
			std::string Selected;             // a zone of the clan chosen ("zone 3"; "": none)
			bool HeldCursor = false;          // `colony zone cursor x z`: where the mouse would be (the captures)
			glm::vec2 Cursor{ 0.0f };
			bool DownL = false, DownR = false;   // a click that did not drag the camera
			glm::vec2 PressL{ 0.0f }, PressR{ 0.0f };
			// what the perimeter (with the cursor while painting) gives: FarmZones::Check, cached on its points
			std::string Key;
			bool Ok = false, Crosses = false;
			std::string Why;
			int Plots = 0;
			float Area = 0.0f;
			std::vector<glm::vec2> Cells;     // the middles of the plots it would have (drawn as dots)
			std::vector<glm::vec2> Clear;     // T337: ... and of those with a tree, a rock or a bush to clear first (ochre dots)
			std::vector<glm::vec2> Walled;    // ... and of those left out: walled by what nobody can clear (red dots)
		};
		ZoneTool Zone;
		// The tool Works, in the tab "works" (ColonyWorks.cpp): a perimeter drawn as the Field's, then what is done in it (level, clear, forest) and
		// how (the height, its edge, the grass back; the saplings' spacing); or a work of the clan chosen. The clicks only queue `colony works ...`.
		struct WorksTool
		{
			bool Painting = false, Closed = false;
			std::vector<glm::vec2> Points;
			std::string Kind = "level";       // level, clear, forest
			bool Mean = true;                 // level: the mean of the ground under it (else Height)
			float Height = 0.0f, Edge = 2.0f, Spacing = 5.0f;
			bool Grass = false;
			std::string Selected;             // a work of the clan chosen ("works 2"; "": none)
			float DragHeight = 0.0f;          // the chosen work's height while its slider is dragged
			bool HeldCursor = false;
			glm::vec2 Cursor{ 0.0f };
			bool DownL = false, DownR = false;
			glm::vec2 PressL{ 0.0f }, PressR{ 0.0f };
			// what the perimeter gives (Earthworks::Check), cached on its points and settings
			std::string Key;
			bool Ok = false, Crosses = false;
			std::string Why;
			float Target = 0.0f;              // the height it would level to (the mean or Height)
			float Area = 0.0f, Low = 0.0f, High = 0.0f, MeanGround = 0.0f, Cut = 0.0f, Fill = 0.0f;
			int Clear = 0, Saplings = 0;
		};
		WorksTool Works;
		// Nomad to settled (ColonySettle.cpp), the tab "settle": a place of the ground looked at as the clan's home (the radial's "A home here...",
		// `colony settle <x> <z>`): what the clan knows of it and the button that settles the clan there for good.
		struct SettleTool
		{
			bool Picked = false;
			glm::vec2 At{ 0.0f };
		};
		SettleTool Settle;
		// T336 (L4/L5): a drag on a cell of Work or on a goal's bar of Stock: which ("person what" / the goal), where it started and the value it
		// shows now; the order is queued once, when the button is let go
		std::string Drag;
		float DragX = 0.0f;
		int DragFrom = 0, DragTo = 0;
		bool BareTitle = false;   // T336: the research queue drawn inside the clan's sheet: its title without its own close
		bool ChronicleOwn = false;   // T342: the colony's chronicle was set to the player's clan once (then the player chooses)
		// T333 (UI): the node being transplanted ("": no tool): a left click on the ground sends it there (`colony transplant to <x> <z>`), a right
		// click or Esc drops it; the reply of the last try (a refusal stays on the hint, as the game's notes do not show in the colony)
		std::string Transplant;
		std::string TransplantReply;
		bool TransplantFailed = false;
		bool TransplantHeld = false;      // `colony transplant cursor <x> <z>`: where the mouse would be (the captures)
		glm::vec2 TransplantCursor{ 0.0f };
		// D111: `colony demolish <building>|off` (the sheet's or the radial's "Pull down"): the building whose sheet asks to confirm ("" none);
		// the confirm queues `game demolish <building>`
		std::string Demolish;
		// T371 (D90 B2): `colony focus <thing>` (the [see] of a person's house and post): the camera went there and the building is ringed until
		// FlashUntil (ImGui's clock); the last post seen of each person this session (not saved: the game has no history of where each one works)
		std::string Flash;
		double FlashUntil = 0.0;
		std::map<std::string, std::string> LastPost;
		// P3-U2 (D90 B2, N7): `colony route <person> on|off` (the "Show route" of a person's sheet): whose last legs are drawn on the ground
		// (Routes, T372); "" none. It goes off when the selection changes (ColonyView.cpp)
		std::string Route;
		// T408 (ColonyStrip.cpp): the strip of people on the right (`colony strip on|off`) and where it was drawn this frame (empty: off)
		bool Strip = true;
		Box StripBox;
	};
}
