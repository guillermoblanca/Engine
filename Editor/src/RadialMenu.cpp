// T271 (documentation/01_diseno/MODO_COLONIA.md §4.2, C1-b): on the god's screen of the colony the player selects several people of its clan (a
// click, Shift+click to add or take one away, a box dragged over the view) and a right click over something opens a radial menu round it: bubbles
// with the icons of the atlas, a short label when the mouse is over one, and the ones that apply but cannot be used now dimmed with why. Each bubble
// only queues the commands a script would type (`game order sel ...` with the selection, `game designate ...` for the clan when nobody is
// selected, `game site ...`, `director ...`, `observer ...`): the UI decides nothing. Over each person with an order its verb's icon, and a news
// card when an order is cut ("Biel dejó la orden: mucha hambre"). `colony select ...` and `colony radial ...` drive the same code headless.
#include "EditorApp.h"
#include "GameTheme.h"
#include "SceneEditor.h"
#include "GB/Game/Scenery.h"
#include "GB/Game/TechVerbs.h"
#include "GB/World/TreeLibrary.h"
#include "GB/Game/Transplant.h"
#include "GB/Game/ColonyDesignations.h"
#include "GB/Game/ResearchQueue.h"
#include "GB/Game/Workshops.h"
#include "GB/Gameplay/Buildings.h"
#include "GB/Gameplay/Resources.h"
#include "GB/Gameplay/FishingSites.h"
#include "GB/Input/InputSource.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <imgui.h>
#include <imgui_internal.h>
#include <sstream>

namespace GB::Editor
{
	namespace
	{
		ImTextureID TextureOf(const Texture2D& t) { return static_cast<ImTextureID>(static_cast<intptr_t>(t.GetID())); }

		// a name inside a command: one word, with _ for its spaces (the game's commands turn them back)
		std::string Word(std::string s)
		{
			for (char& c : s) if (c == ' ') c = '_';
			return s;
		}
		std::string Num(float v)   // (a number inside a command: a point, never the Spanish comma)
		{
			char b[32];
			std::snprintf(b, sizeof b, "%.1f", static_cast<double>(v));
			return b;
		}
		std::string Joined(const std::vector<std::string>& names, const char* sep)
		{
			std::string s;
			for (const std::string& n : names) s += (s.empty() ? "" : sep) + n;
			return s;
		}

		// the label and the icon of a node's work, by the ability its data gives it
		void NodeWork(const std::string& ability, std::string& label, std::string& icon)
		{
			if (ability == "Chop") { label = "Fell"; icon = "chop"; }
			else if (ability == "Mine") { label = "Quarry"; icon = "mine"; }
			else if (ability == "Dig") { label = "Dig"; icon = "mine"; }
			else if (ability == "Collect") { label = "Collect"; icon = "collect"; }
			else { label = "Gather"; icon = "gather"; }
		}

		// the icon of an order's verb over the person that holds it (ColonyOrders::Mandate)
		std::string VerbIcon(const std::string& verb) { return verb == "use" ? "gather" : verb == "follow" ? "expedition" : verb == "transplant" ? "sow" : verb; }

		// T327: how many verbs the clan has still to discover, for the radial's "?" bubble: only over what the people act on (the ground, a node,
		// one of the clan); 0 draws none
		int UnknownVerbs(const Tribe* t, RadialTarget::Kind what)
		{
			using K = RadialTarget::Kind;
			return t && (what == K::Ground || what == K::Node || what == K::Own) ? TechVerbs::Unknown(*t) : 0;
		}

		// the camera does not take the left button while a box is drawn (the rest of the input is the window's)
		class WithoutLeft : public IInputSource
		{
		public:
			explicit WithoutLeft(const IInputSource& in) : m_In(in) {}
			bool IsKeyDown(Key key) const override { return m_In.IsKeyDown(key); }
			bool IsMouseDown(MouseButton b) const override { return b != MouseButton::Left && m_In.IsMouseDown(b); }
			std::pair<double, double> GetMousePosition() const override { return m_In.GetMousePosition(); }
			std::pair<double, double> GetMouseDelta() const override { return m_In.GetMouseDelta(); }
			float GetScrollDelta() const override { return m_In.GetScrollDelta(); }
			bool IsGamepadConnected(int pad) const override { return m_In.IsGamepadConnected(pad); }
			bool IsGamepadButtonDown(GamepadButton b, int pad) const override { return m_In.IsGamepadButtonDown(b, pad); }
			float GetGamepadAxis(GamepadAxis a, int pad, float deadzone) const override { return m_In.GetGamepadAxis(a, pad, deadzone); }
		private:
			const IInputSource& m_In;
		};

		// where a ray of the view meets the terrain (false: the sky, or the camera under the ground)
		bool GroundHit(const Terrain& terrain, const Ray& ray, glm::vec3& out)
		{
			float t = 0.0f;
			if (!RayGround([&terrain](float x, float z) { return terrain.GetHeight(x, z); }, ray, t)) return false;   // (T458: shared with the pick)
			out = ray.Origin + ray.Dir * t;
			return true;
		}
	}

	bool EditorApp::ColonyScreen() const
	{
		return m_Observer.On && m_Observer.Screen && !m_Game.Active && m_Director.Colony() && ColonyTribe() != nullptr;
	}

	const Tribe* EditorApp::ColonyTribe() const
	{
		if (!m_Director.Colony()) return nullptr;
		const Clan* c = m_Clans.Find(static_cast<ClanId>(HandClan()));
		return c && c->Folk ? c->Folk : nullptr;
	}

	void EditorApp::PruneColonySelection()
	{
		const Tribe* t = ColonyTribe();
		std::vector<std::string>& sel = m_Colony.Selection;
		auto own = [&](const std::string& name) { const TribeMember* m = t ? t->FindMember(name) : nullptr; return m && !m->Dead && !m->Player; };
		sel.erase(std::remove_if(sel.begin(), sel.end(), [&](const std::string& n) { return !own(n); }), sel.end());
		// a person picked some other way (the members' table, `pick`) is the selection when it is not in it
		if (own(m_FreeSelected) && std::find(sel.begin(), sel.end(), m_FreeSelected) == sel.end()) sel = { m_FreeSelected };
	}

	void EditorApp::ColonyClicked(const std::string& before, bool shift)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return;
		const std::string picked = m_FreeSelected;
		const TribeMember* m = picked.empty() ? nullptr : t->FindMember(picked);
		std::vector<std::string>& sel = m_Colony.Selection;
		if (m && !m->Dead && !m->Player)
		{
			if (!shift) { sel = { picked }; return; }
			if (const auto it = std::find(sel.begin(), sel.end(), picked); it != sel.end())
			{
				sel.erase(it);   // Shift+click on one selected takes it away; the card goes to the last one left
				m_FreeSelected = sel.empty() ? std::string() : sel.back();
			}
			else sel.push_back(picked);
		}
		else if (shift && !sel.empty()) m_FreeSelected = before;   // (Shift+click on something else keeps the people selected)
		else sel.clear();
	}

	void EditorApp::ColonyBoxSelect(glm::vec2 a, glm::vec2 b, bool add)
	{
		const Tribe* t = ColonyTribe();
		if (!t) return;
		const glm::vec2 lo = glm::min(a, b), hi = glm::max(a, b);
		const glm::vec2 size(static_cast<float>(std::max(m_ViewportW, 1u)), static_cast<float>(std::max(m_ViewportH, 1u)));
		const glm::mat4 viewProj = m_Camera.GetProjection(size.x / size.y) * m_Camera.GetView();
		std::vector<std::string> inside;
		for (const TribeMember& m : t->Members())
		{
			if (m.Dead || m.Player) continue;
			glm::vec3 at;
			glm::vec2 s;
			if (!MemberWhere(m.Name, at) || !ProjectToScreen(viewProj, at + glm::vec3(0.0f, 0.9f, 0.0f), size, s)) continue;   // (its middle)
			if (s.x >= lo.x && s.x <= hi.x && s.y >= lo.y && s.y <= hi.y) inside.push_back(m.Name);
		}
		std::vector<std::string>& sel = m_Colony.Selection;
		if (!add) sel.clear();
		for (const std::string& n : inside) if (std::find(sel.begin(), sel.end(), n) == sel.end()) sel.push_back(n);
		if (!sel.empty()) { if (std::find(sel.begin(), sel.end(), m_FreeSelected) == sel.end()) m_FreeSelected = sel.front(); }
		else if (t->FindMember(m_FreeSelected)) m_FreeSelected.clear();
	}

	RadialTarget EditorApp::RadialTargetOf(const std::string& name, const glm::vec3& ground) const
	{
		RadialTarget r;
		r.Name = name;
		r.At = ground;
		if (name.empty()) { r.What = RadialTarget::Kind::Ground; return r; }
		const Tribe* t = ColonyTribe();
		glm::vec3 at;
		if (const TribeMember* m = AnyMember(name))
		{
			if (MemberWhere(name, at)) r.At = at;
			r.What = t && t->FindMember(name) == m && !m->Player ? RadialTarget::Kind::Own : RadialTarget::Kind::Stranger;
			return r;
		}
		const EntityWorld& world = m_SceneEditor.World();
		if (const EntityId id = world.FindByName(name); id != NullEntity) r.At = glm::vec3(world.WorldMatrix(id)[3]);
		const AbilitySystemComponent* asc = m_Gameplay.Find(name);
		PropKind prop;
		int index = 0;
		if (!asc && ParseSceneryName(name, prop, index)) { r.What = RadialTarget::Kind::Ground; return r; }   // a tree or a rock of the world: the ground at its foot (Fell, Quarry)
		if (!asc) { r.What = RadialTarget::Kind::None; return r; }
		if (asc->HasTag("Resource.Node")) r.What = RadialTarget::Kind::Node;
		else if (BuildingOf(*asc, m_Buildings.Defs))
		{
			bool mine = false;
			if (t && asc->HasTag("Building.Site"))
				for (const std::string& s : t->Designations().SiteOrder(*t)) mine = mine || s == name;
			r.What = mine ? RadialTarget::Kind::Site : RadialTarget::Kind::Building;
		}
		else
		{
			for (const auto& [sid, sp] : m_Ecology.Species) if (asc->HasTag(sp.Tag)) r.What = RadialTarget::Kind::Animal;
			if (r.What != RadialTarget::Kind::Animal) r.What = RadialTarget::Kind::None;
		}
		return r;
	}

	std::vector<RadialOption> EditorApp::RadialOptions(const RadialTarget& target) const
	{
		using K = RadialTarget::Kind;
		std::vector<RadialOption> out;
		const Tribe* t = ColonyTribe();
		if (!t || target.What == K::None) return out;
		std::vector<std::string> sel;
		for (const std::string& n : m_Colony.Selection)
			if (const TribeMember* m = t->FindMember(n); m && !m->Dead && !m->Player) sel.push_back(n);
		const bool any = !sel.empty();
		const std::string nobody = "Choose someone first: a click, Shift+click or a box", later = "Later in the game";
		auto add = [&](const char* id, const std::string& icon, const std::string& label, const std::string& tip, std::vector<std::string> commands, bool needsSel)
		{
			RadialOption o;
			o.Id = id;
			o.Icon = icon;
			o.Label = label;
			o.Tip = tip;
			o.Commands = std::move(commands);
			if (needsSel && !any) { o.Off = true; o.Why = nobody; }
			out.push_back(o);
			return out.size() - 1;
		};
		auto off = [&](size_t i, const std::string& why) { out[i].Off = true; out[i].Why = why; };
		// T327 (ARBOL_TECNICO §11.2.5): a work of a verb the clan does not know is not offered at all (no name, no dimmed bubble): the radial draws
		// one "?" bubble instead, with how many verbs are left to discover (DrawColonyWorld)
		auto knows = [&](const std::string& kind, const std::string& what = std::string()) { return TechVerbs::Allows(*t, kind, what); };
		const std::string at = Num(target.At.x) + " " + Num(target.At.z);
		const std::string name = Word(target.Name);
		switch (target.What)
		{
		case K::Ground:
		{
			PropKind sceneryKind = PropKind::Tree;
			int sceneryIndex = 0;
			const bool rockHere = !target.Name.empty() && ParseSceneryName(target.Name, sceneryKind, sceneryIndex) && sceneryKind == PropKind::Rock;
			const bool treeHere = !target.Name.empty() && !rockHere;
			// T423: with people selected, a tree or a rock of the world is done by them now (made its node, then `use`: ColonyOrders), above the mark
			if (rockHere && any && knows("use", "rock"))
			{
				std::string label, icon;
				NodeWork("Mine", label, icon);
				add("quarry_now", icon, "Quarry now", "The people selected go and break it now, whatever they were doing", { "game order sel quarry " + Num(target.At.x) + " " + Num(target.At.z) }, true);
			}
			if (treeHere && any && knows("use", "tree"))
			{
				std::string label, icon;
				NodeWork("Chop", label, icon);
				add("fell_now", icon, "Fell now", "The people selected go and fell it now, whatever they were doing", { "game order sel fell " + Num(target.At.x) + " " + Num(target.At.z) }, true);
			}
			if (rockHere && knows("designate", "rock"))   // D0: a rock of the world: made the stone node of its size and marked (GB/Game/Quarrying.h)
			{
				std::string label, icon;
				NodeWork("Mine", label, icon);
				add("quarry", icon, "Quarry", "For the clan: whoever can break it takes it, for its stone", { "game quarry " + Num(target.At.x) + " " + Num(target.At.z) }, false);
			}
			if (treeHere && knows("designate", "tree"))   // a tree of the world: made a node of its species and marked (GB/Game/Felling.h)
			{
				std::string label, icon;
				NodeWork("Chop", label, icon);
				add("fell", icon, "Fell", "For the clan: whoever can fell it takes it, for its wood", { "game fell " + Num(target.At.x) + " " + Num(target.At.z) }, false);
			}
			if (treeHere)   // ... and what it gives besides (acorns, resin, nuts...): gathered by hand, the tree left standing
			{
				std::vector<SceneryProp> found;
				if (t->Scenery()) t->Scenery().Around(glm::vec2(target.At.x, target.At.z) - glm::vec2(0.2f), glm::vec2(target.At.x, target.At.z) + glm::vec2(0.2f), found);
				for (const SceneryProp& s : found)
				{
					if (s.Name != target.Name) continue;
					const auto yield = m_NodeDefs.find(TreeYieldOf(s.Species));
					if (yield == m_NodeDefs.end() || !knows("designate", yield->first)) break;
					std::string label, icon;
					NodeWork(yield->second.Ability, label, icon);
					add("harvest", icon, "Harvest", "For the clan: what this tree gives besides its wood, gathered by hand", { "game fell " + Num(target.At.x) + " " + Num(target.At.z) + " yield" }, false);
					break;
				}
			}
			if (target.Name.empty() && t->Scenery() && t->Scenery().Loose)   // a fallen trunk or a shrub of the undergrowth here: logs or branches (Felling.h)
			{
				std::vector<SceneryProp> loose;
				const glm::vec2 p(target.At.x, target.At.z);
				t->Scenery().Loose(p - glm::vec2(1.5f), p + glm::vec2(1.5f), loose);
				const SceneryProp* best = nullptr;
				for (const SceneryProp& s : loose)
					if (!best || glm::distance(glm::vec2(s.Position.x, s.Position.z), p) < glm::distance(glm::vec2(best->Position.x, best->Position.z), p)) best = &s;
				if (const auto def = best ? m_NodeDefs.find(best->Node) : m_NodeDefs.end(); def != m_NodeDefs.end() && knows("designate", "tree"))
				{
					std::string label, icon;
					NodeWork(def->second.Ability, label, icon);
					const bool chop = def->second.Ability == "Chop";
					if (any && knows("use", "tree"))   // T423: the people selected take it now
						add("take_now", icon, chop ? "Take the trunk now" : "Take the branches now", "The people selected go and take it now, whatever they were doing",
							{ "game order sel fell " + Num(best->Position.x) + " " + Num(best->Position.z) }, true);
					add(chop ? "fell" : "harvest", icon, chop ? "Take the trunk" : "Take the branches",
						chop ? "For the clan: whoever can cut it takes this fallen trunk, for its logs" : "For the clan: the branches of this shrub, gathered by hand",
						{ "game fell " + Num(best->Position.x) + " " + Num(best->Position.z) }, false);
				}
			}
			// T411: on the water over a school of fish, its fishing spot on the bank (FishingSites.h): fished by the people selected now, or marked
			if (const std::string spot = target.Name.empty() ? FishingSiteAt(target.At) : std::string(); !spot.empty() && (any ? knows("use", kFishingNode) : knows("designate", kFishingNode)))
			{
				const size_t fish = add("fish", "fish", "Fish here", any ? "The people selected fish here now, from the bank" : "For the clan: whoever can fish takes it",
					{ any ? "game order sel use " + Word(spot) : "game designate " + Word(spot) }, false);
				if (const AbilitySystemComponent* node = m_Gameplay.Find(spot); node && ResourceSystem::Amount(*node) <= 0) off(fish, "Fished empty: the fish come back in a while");
			}
			if (knows("goto")) add("goto", "goto", "Go here", "The people selected walk here", { "game order sel goto " + at }, true);
			if (knows("forage") && t->Config.Econ.Farming.Forage.On())   // D114: wild seed on the ground (GB/Game/SeedForage.h)
				add("forage_seeds", "sow", "Look for seeds", "The people selected search the ground here for wild seeds and bring them to the store", { "game order sel forage " + at }, true);
			if (knows("farm", "till")) add("field_here", "till", "A field here...", "Mark out a field: this is its first point", { "colony zone start", "colony zone point " + at }, false);   // T281
			add("build_here", "build", "Build here...", "The buildings, to place one here", { "director hand build" }, false);
			if (!t->Settled())   // nomad to settled (ColonySettle.cpp): what the clan knows of the place as its home, and settling there
				add("settle_here", "explore", "A home here...", "What the clan knows of this place as its home; it settles here if you say so", { "colony settle " + at }, false);
			break;
		}
		case K::Node:
		{
			const AbilitySystemComponent* asc = m_Gameplay.Find(target.Name);
			std::string ability, nodeKind;
			for (const auto& [kind, def] : m_NodeDefs) if (asc && asc->HasTag("Resource.Node." + kind)) { ability = def.Ability; nodeKind = kind; }
			std::string label, icon;
			NodeWork(ability, label, icon);
			const ColonyDesignations::Mark* mark = t->Designations().MarkOf(target.Name);
			const bool mayMark = knows("designate", nodeKind);
			if (any ? knows("use", nodeKind) : mayMark)
			{
				const size_t use = add("use", icon, label, any ? "The people selected go and do it now" : "For the clan: whoever can do it takes it",
					{ any ? "game order sel use " + name : "game designate " + name }, false);
				if (asc && ResourceSystem::Amount(*asc) <= 0) off(use, "There is nothing left in it");
			}
			if (mayMark)
				add("mark_all", "explore", ability == "Chop" || ability == "Gather" ? "Mark the whole stand" : "Mark the whole deposit",
					"Every one of its kind around it, for the clan", { "game designate " + name + " all" }, false);
			if (mark)
			{
				const size_t up = add("priority_up", icon, "Priority up", "The clan does it before the rest", { "game designate " + name + " " + std::to_string(std::max(1, mark->Priority - 1)) }, false);
				out[up].Arrow = true;
				if (mark->Priority <= 1) off(up, "It is already the first");
				add("unmark", "state.cannot", "Remove the mark", "The clan stops doing it", { "game designate " + name + " off" }, false);
			}
			// T333: move it somewhere else (then a click on the ground: DrawTransplantWorld), only over a node that can be moved and whose verb the clan
			// knows (T327: else no bubble, not even a dimmed one)
			if (const ResourceNodeDef* movable = Transplant::DefOf(*t, target.Name); movable && TechVerbs::Knows(*t, movable->Transplant.Verb))
				add("transplant", "sow", "Transplant...", "Dig it up and plant it somewhere else: then a click on the ground", { "colony transplant " + name }, false);
			// T373 (HOGARES_Y_SABER B5, P1): the clan does not experiment on its own; this puts what the node teaches first in the research queue
			// (added, or moved up when it was there). Only a technology it may research now or has queued (the unknown stays hidden).
			if (const std::string tech = ResearchQueue::ForNode(*t, nodeKind); !tech.empty())
				add("research", "experiment", "Research this", "What this teaches goes first in the research queue", { "game research top " + tech }, false);
			if (knows("goto")) add("goto", "goto", "Go", "The people selected walk to it", { "game order sel goto " + at }, true);
			break;
		}
		case K::Own:
		{
			std::vector<std::string> others;
			for (const std::string& n : sel) if (n != target.Name) others.push_back(n);
			const std::string who = Joined(others, ",");
			for (const char* verb : { "talk", "follow" })
			{
				if (!knows(verb)) continue;
				const bool talks = std::string(verb) == "talk";
				const size_t i = add(verb, talks ? "talk" : "expedition", talks ? "Talk" : "Follow", talks ? "The people selected go and talk to this person" : "The people selected follow this person",
					{ "game order " + who + " " + verb + " " + name }, true);
				if (any && others.empty()) off(i, "Choose someone else first");
			}
			add("trade", "make", "Change trade", "Its sheet, to pick its trade", { "observer person " + name, "director hand calling " + name }, false);
			if (t->Colony().Has(target.Name)) add("cancel", "state.cannot", "Cancel the order", "It goes back to its own life", { "game order " + name + " cancel" }, false);
			break;
		}
		case K::Stranger:
			off(add("talk", "talk", "Talk", "Your people go and talk to this person", {}, false), "Only with the people of your clan, for now");
			off(add("barter", "trade", "Trade", "Exchange goods with its clan", {}, false), later);
			off(add("attack", "fight", "Attack", "Your people attack this person", {}, false), later);
			off(add("invite", "migrate", "Invite to join", "Ask this person to join your clan", {}, false), later);
			break;
		case K::Animal:
			if (knows("hunt")) add("hunt", "hunt", "Hunt", "The people selected hunt it", { "game order sel hunt " + name }, true);   // T411
			off(add("follow", "expedition", "Follow", "The people selected follow it", {}, false), "Only with the people of your clan, for now");
			break;
		case K::Site:
		{
			if (knows("build")) add("build", "build", "Build / help", "The people selected bring what it lacks and build it", { "game order sel build " + name }, true);
			if (knows("deliver")) add("deliver", "deliver", "Bring material", "The people selected only carry what it lacks", { "game order sel deliver " + name }, true);
			const std::vector<std::string> order = t->Designations().SiteOrder(*t);
			const auto it = std::find(order.begin(), order.end(), target.Name);
			const size_t up = add("priority_up", "build", "Priority up", "The clan works on it before the others", { "game site " + name + " up" }, false);
			out[up].Arrow = true;
			if (it == order.begin()) off(up, "It is already the first");
			const size_t down = add("priority_down", "build", "Priority down", "The clan works on it after the others", { "game site " + name + " down" }, false);
			out[down].Arrow = out[down].Down = true;
			if (it == order.end() || it + 1 == order.end()) off(down, "It is already the last");
			add("cancel_plan", "state.cannot", "Cancel the plan", "What was brought goes back to the store", { "game site cancel " + name }, false);
			break;
		}
		case K::Building:
			// TL9 (TALLERES 5.3): over a workshop of the clan, who works it and what it makes; with people selected they are assigned there
			if (Workshops::Site shop; Workshops::Find(*t, target.Name, shop))
			{
				std::vector<std::string> assign;
				for (const std::string& n : sel) assign.push_back("game workshop " + name + " assign " + Word(n));
				if (assign.empty()) assign = { "colony inspect " + name, "colony workshop " + name + " assign" };
				add("assign", "talk", "Assign to...", any ? "The people selected work here: its work goes before their table" : "Its sheet, with the list of who can work here", assign, false);
				add("orders", "make", "Order...", "Its sheet, with the recipes to order here", { "colony inspect " + name, "colony workshop " + name + " add" }, false);
			}
			// D111: Upgrade, Move and Pull down on a building of the clan, as its sheet (BuildingActionsOf); no Repair: buildings do not wear and
			// nothing damages them yet. Pull down opens the sheet asking to confirm.
			if (const BuildingActions acts = BuildingActionsOf(target.Name); acts.Own)
			{
				const size_t up = add("upgrade", "make", "Upgrade", "Rebuild it better on its spot", { "game upgrade " + name }, false);
				if (!acts.UpgradeWhy.empty()) off(up, acts.UpgradeWhy);
				const size_t mv = add("move", "haul", "Move", "Place it elsewhere; the old one comes down when the new stands", { "director hand move " + name }, false);
				if (!acts.MoveWhy.empty()) off(mv, acts.MoveWhy);
				const size_t down = add("demolish", "chop", "Pull down", "Half its material back to the store", { "colony inspect " + name, "colony demolish " + name }, false);
				if (!acts.DemolishWhy.empty()) off(down, acts.DemolishWhy);
			}
			break;
		default:
			break;
		}
		// the orders to the people selected: who of them cannot take one now, and why (what ColonyOrders::Give would refuse); none can: Off
		std::vector<std::pair<std::string, std::string>> unfit;
		for (const std::string& n : sel)
		{
			const TribeMember* m = t->FindMember(n);
			const std::string& job = m->Job;
			std::string why = job == "fight" ? "in a fight" : job == "flee" ? "fleeing" : job == "raid" ? "on a raid" : job == "expedition" || job == "migrate" ? "away from the camp" : std::string();
			if (why.empty()) why = ColonyOrders::Unfit(*t, *m);
			if (!why.empty()) unfit.push_back({ n, why });
		}
		if (!unfit.empty())
			for (RadialOption& o : out)
			{
				if (o.Off || o.Commands.empty() || o.Commands.front().rfind("game order ", 0) != 0 || o.Commands.front().rfind("game order " + name + " ", 0) == 0) continue;
				size_t asked = 0;   // (talk and follow go to the others of the selection: the target itself is not asked)
				for (const std::string& n : sel) if (n != target.Name || target.What != K::Own) ++asked;
				for (const auto& u : unfit) if (u.first != target.Name || target.What != K::Own) o.Unfit.push_back(u);
				if (!o.Unfit.empty() && o.Unfit.size() >= asked) { o.Off = true; o.Why = "Nobody selected can now"; }
			}
		return out;
	}

	void EditorApp::OpenRadial(const RadialTarget& t)
	{
		m_Colony.Open = t.What != RadialTarget::Kind::None && (!RadialOptions(t).empty() || UnknownVerbs(ColonyTribe(), t.What) > 0);
		m_Colony.Target = t;
		m_Colony.Hover.clear();
	}

	CommandResult EditorApp::RunRadial(const std::string& id)
	{
		if (!m_Colony.Open) return { false, "no radial open" };
		for (const RadialOption& o : RadialOptions(m_Colony.Target))
		{
			if (o.Id != id) continue;
			if (o.Off) return { false, id + " cannot now: " + o.Why };
			m_Colony.Open = false;
			// run now (a bubble's click comes here through the console, from the frame's queue of commands): `sel` is written out as the names it
			// stands for, so the log and a replay keep who was ordered
			PruneColonySelection();
			const std::string names = Joined(m_Colony.Selection, ",");
			bool ok = true;
			std::string done;
			for (std::string c : o.Commands)
			{
				if (c.rfind("game order sel ", 0) == 0) c = "game order " + names + c.substr(14);
				const CommandResult r = Execute(c);
				ok = ok && r.Ok;
				done += (done.empty() ? "" : "; ") + c + " -> " + r.Message;
			}
			return { ok, id + ": " + done };
		}
		return { false, "the radial has no " + id };
	}

	bool EditorApp::ColonyMasksLeft() const
	{
		return ColonyScreen() && m_PressedInViewport && !ImGui::GetIO().KeyAlt;
	}

	const IInputSource& EditorApp::ColonyInput() const
	{
		static WithoutLeft masked(GetInput());   // (the window's input lives as long as the editor)
		return masked;
	}

	namespace
	{
		// a key of Dear ImGui by its name in controls.keys ("B", "F1", "Escape"), case aside; ImGuiKey_None when there is none
		ImGuiKey ColonyKeyNamed(const std::string& name)
		{
			for (int i = ImGuiKey_NamedKey_BEGIN; i < ImGuiKey_NamedKey_END; ++i)
			{
				const std::string n = ImGui::GetKeyName(static_cast<ImGuiKey>(i));
				if (n.size() == name.size() && std::equal(n.begin(), n.end(), name.begin(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); }))
					return static_cast<ImGuiKey>(i);
			}
			return ImGuiKey_None;
		}

		// QoL 2026-12-18: the shortcuts of the colony's bar. Each reuses the action of controls.keys that names the same thing in the player's game
		// (so player.json and the player's settings rebind both, and GameKeys never meets an action it does not know); the key in the second column
		// is the one used when the controls do not name the action. None of them is a key the colony's screen already reads (WASD/QE/RF camera,
		// M map, P pause, = and - speed, Tab and 1-9 in the build grid, Enter and Backspace of Field and Works, F5/F8/F9/F12 of the shell).
		struct BarKey { const char* Bar; const char* Action; const char* Default; };
		constexpr BarKey kBarKeys[] = {
			{ "build", "build", "B" }, { "research", "tech", "K" }, { "work", "jobs", "J" }, { "stock", "inventory", "I" },
			{ "clan", "village", "U" }, { "chronicle", "story", "N" }, { "codex", "codex", "F1" } };
	}

	std::string EditorApp::ColonyBarKey(const std::string& bar) const
	{
		for (const BarKey& k : kBarKeys)
			if (bar == k.Bar)
			{
				const auto it = m_Controls.Keys.find(k.Action);
				return it != m_Controls.Keys.end() ? it->second : std::string(k.Default);
			}
		return {};
	}

	void EditorApp::ColonyKeys()
	{
		// the big map (ColonyGuide.cpp): the controls' key "map" (M) opens and closes it on the colony's screen, Esc closes it before anything else
		if (ColonyScreen() && !ImGui::GetIO().WantTextInput)
		{
			const auto mapKey = m_Controls.Keys.find("map");
			const ImGuiKey k = mapKey != m_Controls.Keys.end() ? ColonyKeyNamed(mapKey->second) : ImGuiKey_M;
			// the bar's shortcuts (kBarKeys): each runs what a click on its button runs (T413: the encyclopedia's F1 is one of them). Not under the pause
			// menu, the console or a held Ctrl (the editor's Ctrl+S, Ctrl+D...)
			const ImGuiIO& io = ImGui::GetIO();
			if (!m_Shell.Pause && !m_Game.Console && !io.KeyCtrl && !io.KeyAlt)
				for (const BarKey& b : kBarKeys)
				{
					const ImGuiKey key = ColonyKeyNamed(ColonyBarKey(b.Bar));
					if (key == ImGuiKey_None || !ImGui::IsKeyPressed(key, false)) continue;
					const std::string bar = b.Bar;
					if (bar == "build") m_UiCommands.push_back(m_Hand.Menu == "build" || !m_Hand.Building.empty() ? "director hand off" : "director hand build");
					else if (bar == "codex") m_UiCommands.push_back(m_Colony.Tab == "codex" ? "colony codex close" : "colony codex open");
					else m_UiCommands.push_back(m_Colony.Tab == bar ? std::string("colony tab off") : "colony tab " + bar);
				}
			if (k != ImGuiKey_None && ImGui::IsKeyPressed(k, false))
				m_UiCommands.push_back("colony map big");
			else if (m_Guide.Big && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
			{
				m_UiCommands.push_back("colony map big off");
				ImGui::SetKeyOwner(ImGuiKey_Escape, ImHashStr("colony_radial"), ImGuiInputFlags_LockThisFrame);
				return;
			}
		}
		ZoneKeys();   // T281: Enter, Backspace and Esc of the tool Field first (its Esc drops the perimeter before the tab closes)
		// T333: Esc drops the transplant being placed before anything else
		if (!m_Colony.Transplant.empty() && ColonyScreen() && !ImGui::GetIO().WantTextInput && ImGui::IsKeyPressed(ImGuiKey_Escape, false))
		{
			m_UiCommands.push_back("colony transplant off");
			ImGui::SetKeyOwner(ImGuiKey_Escape, ImHashStr("colony_radial"), ImGuiInputFlags_LockThisFrame);
			return;
		}
		const bool tab = !m_Colony.Tab.empty() && ColonyScreen() && !m_Observer.Tree;   // (a tab hidden under the tree of knowledge does not take the Esc)
		// QoL 2026-12-18: then the sheet of the selection, once nothing else is open (the ghost, the build grid, the tree, the pause menu and the
		// console keep their own Esc first: ShellKeys and ObserverKeys); only with nothing open does Esc reach the pause menu
		const bool sheet = !m_FreeSelected.empty() && ColonyScreen() && !m_Observer.Tree && m_Hand.Building.empty() && m_Hand.Menu.empty() && !m_Shell.Pause && !m_Game.Console;
		if ((!m_Colony.Open && !tab && !sheet) || ImGui::GetIO().WantTextInput) return;
		if (!ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return;
		if (m_Colony.Open) m_Colony.Open = false;
		else if (tab) m_Colony.Tab.clear();   // T308: then the tab Work or Stock (only reached when it is drawn)
		else { m_UiCommands.push_back("colony select none"); m_UiCommands.push_back("colony inspect off"); }
		// Esc only closes the radial (or the tab) this frame: the shell's pause menu and the god's screen's "back to the editor" do not see it
		ImGui::SetKeyOwner(ImGuiKey_Escape, ImHashStr("colony_radial"), ImGuiInputFlags_LockThisFrame);
	}

	void EditorApp::ColonyNotices()
	{
		const Tribe* t = ColonyTribe();
		if (!t) return;
		const std::vector<ColonyOrders::Notice>& all = t->Colony().Notices();
		auto key = [](const ColonyOrders::Notice& n) { return std::to_string(n.At) + "|" + n.Member + "|" + n.Reason; };
		size_t from = 0;
		if (!m_Colony.NoticeKey.empty())
			for (size_t i = all.size(); i-- > 0;)
				if (key(all[i]) == m_Colony.NoticeKey) { from = i + 1; break; }
		if (from >= all.size()) return;
		const double now = ImGui::GetTime();
		for (size_t i = from; i < all.size(); ++i)
		{
			const TribeMember* m = t->FindMember(all[i].Member);
			// the clan's own line ("Biel (forager) drops the order: very hungry"): es.json's phrase translates it
			m_Colony.Notes.push_back({ all[i].Member + " (" + (m ? m->Role : std::string("-")) + ") drops the order: " + all[i].Reason, now });
		}
		m_Colony.NoticeKey = key(all.back());
		while (m_Colony.Notes.size() > 8) m_Colony.Notes.erase(m_Colony.Notes.begin());
	}

	void EditorApp::DrawColonyWorld(float ox, float oy, float w, float h)
	{
		if (!ColonyScreen()) { m_Colony.Open = m_Colony.Boxing = m_Colony.RightDown = false; return; }
		namespace T = GameTheme;
		const Lang& L = m_Lang;
		ImGuiIO& io = ImGui::GetIO();
		const Tribe& t = *ColonyTribe();
		PruneColonySelection();
		ColonyNotices();
		const glm::vec2 size(w, h), mouse(io.MousePos.x - ox, io.MousePos.y - oy);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		ImDrawList* dl = ImGui::GetWindowDrawList();   // (the viewport: under the cards)
		auto screen = [&](const glm::vec3& p, ImVec2& s) { glm::vec2 v; if (!ProjectToScreen(viewProj, p, size, v)) return false; s = ImVec2(ox + v.x, oy + v.y); return true; };

		// ---- an ochre ring on the ground round each person selected (the era's selection border: ochre over a dark outline)
		for (const std::string& name : m_Colony.Selection)
		{
			glm::vec3 at;
			if (!MemberWhere(name, at)) continue;
			ImVec2 ring[24];
			bool ok = true;
			for (int i = 0; i < 24 && ok; ++i)
			{
				const float a = 6.2831853f * static_cast<float>(i) / 24.0f, x = at.x + 0.6f * std::cos(a), z = at.z + 0.6f * std::sin(a);
				const float y = m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z) + 0.06f : at.y + 0.06f;
				ok = screen(glm::vec3(x, y, z), ring[i]);
			}
			if (!ok) continue;
			dl->AddConvexPolyFilled(ring, 24, T::Faded(T::Ochre, 0.16f));
			dl->AddPolyline(ring, 24, T::Outline, ImDrawFlags_Closed, 4.5f);
			dl->AddPolyline(ring, 24, T::Ochre, ImDrawFlags_Closed, 2.5f);
		}

		// ---- over each person holding an order, its verb's icon (small, beside the head): the mandate
		for (const auto& [name, d] : t.Colony().All())
		{
			glm::vec3 at;
			ImVec2 head;
			glm::vec2 uv0, uv1;
			std::string icon = VerbIcon(d.Verb);
			if (d.Verb == "use")
				if (const AbilitySystemComponent* node = m_Gameplay.Find(d.Target))
					for (const auto& [kind, def] : m_NodeDefs)
						if (node->HasTag("Resource.Node." + kind)) { std::string label; NodeWork(def.Ability, label, icon); }
			if (!MemberWhere(name, at) || !screen(at + glm::vec3(0.0f, 2.0f, 0.0f), head) || !IconUv(icon, uv0, uv1)) continue;
			const ImVec2 c(head.x + 20.0f, head.y + 6.0f);
			const float r = 13.0f;
			dl->AddCircleFilled(c, r + 2.0f, T::Outline, 20);
			dl->AddCircleFilled(c, r, T::Parchment, 20);
			dl->AddCircle(c, r, T::Ochre, 20, 2.0f);
			dl->AddImage(TextureOf(*m_IconTexture), ImVec2(c.x - r + 3.0f, c.y - r + 3.0f), ImVec2(c.x + r - 3.0f, c.y + r - 3.0f), ImVec2(uv0.x, uv0.y), ImVec2(uv1.x, uv1.y));
		}

		// ---- the box a left drag draws (EditorApp::DrawGizmo selects on the release; the camera does not turn meanwhile: ColonyMasksLeft)
		if (m_PressedInViewport && ImGui::IsMouseDown(0) && !io.KeyAlt && m_Hand.Building.empty())
		{
			if (!m_Colony.Boxing && glm::distance(mouse, m_PressPos) >= 5.0f) { m_Colony.Boxing = true; m_Colony.BoxFrom = m_PressPos; }
			if (m_Colony.Boxing) m_Colony.BoxTo = mouse;
		}
		if (m_Colony.Boxing)
		{
			const ImVec2 a(ox + std::min(m_Colony.BoxFrom.x, m_Colony.BoxTo.x), oy + std::min(m_Colony.BoxFrom.y, m_Colony.BoxTo.y));
			const ImVec2 b(ox + std::max(m_Colony.BoxFrom.x, m_Colony.BoxTo.x), oy + std::max(m_Colony.BoxFrom.y, m_Colony.BoxTo.y));
			dl->AddRectFilled(a, b, T::Faded(T::Ochre, 0.12f));
			dl->AddRect(a, b, T::Outline, 0.0f, 0, 3.5f);
			dl->AddRect(a, b, T::Ochre, 0.0f, 0, 1.5f);
		}

		// ---- T281: the tool Field: the perimeter being drawn, its label and the outlines of the clan's zones (ColonyZones.cpp)
		DrawZoneWorld(ox, oy, w, h);
		DrawTransplantWorld(ox, oy, w, h);   // T333

		// ---- the right button: a click (not a drag, which pans) opens the radial over what is under it; never while a building is being placed nor
		// while a field is drawn (there it takes the last point away)
		if (m_ViewportHovered && ImGui::IsMouseClicked(1) && m_Hand.Building.empty() && !ZonePainting() && m_Colony.Transplant.empty()) { m_Colony.RightDown = true; m_Colony.RightAt = mouse; }
		if (m_Colony.RightDown && ImGui::IsMouseReleased(1))
		{
			m_Colony.RightDown = false;
			if (m_ViewportHovered && m_Hand.Building.empty() && glm::distance(mouse, m_Colony.RightAt) < 5.0f)
			{
				const Ray ray = ScreenRay(m_Camera, mouse / size, w / std::max(h, 1.0f));
				glm::vec3 ground(0.0f);
				std::string picked = PickSelectable(ray);
				if (picked.empty()) picked = PickSceneryTree(ray);   // T410: a tree of the world is wood too ("Fell")
				const bool hit = m_World.IsBuilt() && GroundHit(m_World.GetTerrain(), ray, ground);
				if (!picked.empty() || hit) OpenRadial(RadialTargetOf(picked, ground));
				else m_Colony.Open = false;
			}
		}

		// ---- the radial: bubbles round what it was opened over
		if (!m_Colony.Open) return;
		const std::vector<RadialOption> options = RadialOptions(m_Colony.Target);
		const int unknown = UnknownVerbs(&t, m_Colony.Target.What);   // T327: the "?" bubble, after the real ones
		if ((options.empty() && unknown == 0) || (!m_Colony.Target.Name.empty() && m_Colony.Target.What != RadialTarget::Kind::Ground && !m_Gameplay.Find(m_Colony.Target.Name) && !AnyMember(m_Colony.Target.Name)))
		{
			m_Colony.Open = false;   // (what it was over is gone)
			return;
		}
		RadialTarget& target = m_Colony.Target;
		if (target.What == RadialTarget::Kind::Own || target.What == RadialTarget::Kind::Stranger) MemberWhere(target.Name, target.At);   // (it follows a person that walks)
		ImVec2 centre;
		if (!screen(target.At + glm::vec3(0.0f, target.What == RadialTarget::Kind::Ground ? 0.0f : 1.0f, 0.0f), centre)) { m_Colony.Open = false; return; }
		const int real = static_cast<int>(options.size()), n = real + (unknown > 0 ? 1 : 0);
		// what it is over, in the middle on a card: the bubbles go round it, clear of the card
		std::string what;
		switch (target.What)
		{
		case RadialTarget::Kind::Ground: what = L.Text("Here"); break;
		case RadialTarget::Kind::Own: case RadialTarget::Kind::Stranger: what = target.Name; break;
		default: what = Lang::Cap(L.Entity(target.Name)); break;
		}
		const ImVec2 ts = ImGui::CalcTextSize(what.c_str());
		const float bubble = 25.0f;
		const float ring = std::max({ 66.0f, 2.0f * (bubble + 5.0f) * static_cast<float>(n) / 6.2831853f, ts.x * 0.5f + T::Pad + bubble + 6.0f });
		const float reach = ring + bubble + 4.0f;
		// inside the view and off the god's bar and the open book (their boxes of the last frame), so no bubble hides under a panel
		const ObserverState::Box& book = m_Observer.BookBox;
		const float right = book.X1 > book.X0 && book.X0 > ox + 2.0f * reach ? book.X0 - 4.0f : ox + w;
		const float top = std::max(oy, m_Observer.BarBottom + 4.0f);
		centre.x = std::clamp(centre.x, ox + reach, std::max(ox + reach, right - reach));
		centre.y = std::clamp(centre.y, top + reach, std::max(top + reach, oy + h - reach));
		ImGui::SetNextWindowPos(ImVec2(centre.x - reach, centre.y - reach));
		ImGui::SetNextWindowSize(ImVec2(2.0f * reach, 2.0f * reach));
		ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoFocusOnAppearing;
		if (ImGui::Begin("Radial##colony", nullptr, flags))
		{
			ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());   // (over the cards and the book, drawn after it)
			const T::Scope theme;
			ImDrawList* rl = ImGui::GetWindowDrawList();
			ImDrawList* fg = ImGui::GetForegroundDrawList();   // (the label card may stick out of the radial's window)
			T::Card(rl, ImVec2(centre.x - ts.x * 0.5f - T::Pad, centre.y - ts.y * 0.5f - 4.0f), ImVec2(centre.x + ts.x * 0.5f + T::Pad, centre.y + ts.y * 0.5f + 4.0f), T::Ochre);
			rl->AddText(ImVec2(centre.x - ts.x * 0.5f, centre.y - ts.y * 0.5f), T::Bone, what.c_str());
			int hovered = -1;
			for (int i = 0; i < n; ++i)
			{
				const float a = -1.5707963f + 6.2831853f * static_cast<float>(i) / static_cast<float>(n);   // (the first at the top, clockwise)
				const ImVec2 c(centre.x + ring * std::cos(a), centre.y + ring * std::sin(a));
				if (i == real)   // T327: what the clan does not know yet: a "?" and how many, never their names; a click does nothing
				{
					ImGui::SetCursorScreenPos(ImVec2(c.x - bubble, c.y - bubble));
					ImGui::InvisibleButton("unknown", ImVec2(2.0f * bubble, 2.0f * bubble));
					const bool hover = ImGui::IsItemHovered() || m_Colony.Hover == "unknown";
					if (hover) hovered = i;
					rl->AddLine(ImVec2(centre.x + (ts.x * 0.5f + T::Pad) * std::cos(a), centre.y + (ts.y * 0.5f + 4.0f) * std::sin(a)), ImVec2(c.x - bubble * std::cos(a), c.y - bubble * std::sin(a)), T::Faded(T::Outline, 0.6f), 2.0f);
					rl->AddCircleFilled(c, bubble + 2.5f, T::Outline, 28);
					rl->AddCircleFilled(c, bubble, hover ? T::HideHover : T::HideRaised, 28);
					rl->AddCircle(c, bubble, hover ? T::OchreHover : T::Ochre, 28, hover ? 3.0f : 2.0f);
					const float fs = ImGui::GetFontSize() * 2.0f;
					const ImVec2 qs = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, "?");
					rl->AddText(ImGui::GetFont(), fs, ImVec2(c.x - qs.x * 0.5f, c.y - qs.y * 0.5f), T::Ochre, "?");
					const std::string count = std::to_string(unknown);   // (the number on a dark tab at the bubble's lower right)
					const ImVec2 cs = ImGui::CalcTextSize(count.c_str());
					const ImVec2 b0(c.x + bubble * 0.45f, c.y + bubble * 0.35f), b1(b0.x + cs.x + 8.0f, b0.y + cs.y + 4.0f);
					rl->AddRectFilled(b0, b1, T::Outline, 4.0f);
					rl->AddRect(b0, b1, T::Ochre, 4.0f, 0, 1.0f);
					rl->AddText(ImVec2(b0.x + 4.0f, b0.y + 2.0f), T::Bone, count.c_str());
					continue;
				}
				const RadialOption& o = options[static_cast<size_t>(i)];
				ImGui::SetCursorScreenPos(ImVec2(c.x - bubble, c.y - bubble));
				ImGui::PushID(o.Id.c_str());
				const bool pressed = ImGui::InvisibleButton("bubble", ImVec2(2.0f * bubble, 2.0f * bubble));
				ImGui::PopID();
				const bool hover = ImGui::IsItemHovered() || m_Colony.Hover == o.Id;
				if (hover) hovered = i;
				if (pressed && !o.Off) m_UiCommands.push_back("colony radial do " + o.Id);   // (through the console: the replay and the log see it as a script does)
				const float r = hover && !o.Off ? bubble + 3.0f : bubble;
				rl->AddLine(ImVec2(centre.x + (ts.x * 0.5f + T::Pad) * std::cos(a), centre.y + (ts.y * 0.5f + 4.0f) * std::sin(a)), ImVec2(c.x - r * std::cos(a), c.y - r * std::sin(a)), T::Faded(T::Outline, 0.6f), 2.0f);
				rl->AddCircleFilled(c, r + 2.5f, T::Outline, 28);
				rl->AddCircleFilled(c, r, o.Off ? T::HideRaised : hover ? T::Parchment : T::Faded(T::Parchment, 0.92f), 28);
				rl->AddCircle(c, r, o.Off ? T::HideLine : hover ? T::OchreHover : T::Ochre, 28, hover ? 3.0f : 2.0f);
				glm::vec2 uv0, uv1;
				if (IconUv(o.Icon, uv0, uv1))
				{
					const float s = r * 0.72f;
					rl->AddImage(TextureOf(*m_IconTexture), ImVec2(c.x - s, c.y - s), ImVec2(c.x + s, c.y + s), ImVec2(uv0.x, uv0.y), ImVec2(uv1.x, uv1.y), o.Off ? IM_COL32(255, 255, 255, 90) : IM_COL32_WHITE);
				}
				if (o.Arrow)   // the priorities: an ochre arrow on the bubble's edge, up or down
				{
					const ImVec2 p(c.x + r * 0.62f, c.y - r * 0.55f);
					const float s = 7.0f, d = o.Down ? -1.0f : 1.0f;
					const ImVec2 tri[3] = { ImVec2(p.x, p.y - s * d), ImVec2(p.x - s, p.y + s * 0.8f * d), ImVec2(p.x + s, p.y + s * 0.8f * d) };
					rl->AddTriangleFilled(tri[0], tri[1], tri[2], o.Off ? T::HideLine : T::Ochre);
					rl->AddTriangle(tri[0], tri[1], tri[2], T::Outline, 1.5f);
				}
				if (o.Off)   // (a slash: it cannot be used now; the card says why)
					rl->AddLine(ImVec2(c.x - r * 0.55f, c.y + r * 0.55f), ImVec2(c.x + r * 0.55f, c.y - r * 0.55f), T::Faded(T::Bad, 0.8f), 2.5f);
			}
			// the label of the bubble under the mouse, on a card beside it (on the side away from the middle): what it does and, when it cannot, why
			if (hovered >= 0)
			{
				static const RadialOption kUnknown;
				const bool isUnknown = hovered == real;
				const RadialOption& o = isUnknown ? kUnknown : options[static_cast<size_t>(hovered)];
				const float a = -1.5707963f + 6.2831853f * static_cast<float>(hovered) / static_cast<float>(n);
				const ImVec2 c(centre.x + ring * std::cos(a), centre.y + ring * std::sin(a));
				std::vector<std::pair<std::string, ImU32>> lines;
				if (isUnknown)
					lines = { { L.Text("To discover"), T::Ochre }, { unknown == 1 ? L.Text("1 action to discover") : L.Text("{0} actions to discover", unknown), T::Bone },
						{ L.Text("The clan learns them with new knowledge"), T::BoneDim } };
				else lines = { { L.Text(o.Label), T::Ochre }, { L.Text(o.Tip), T::Bone } };
				if (!o.Commands.empty() && !o.Off && o.Commands.front().rfind("game order sel ", 0) == 0) lines.push_back({ Joined(m_Colony.Selection, ", "), T::BoneDim });
				if (o.Off) lines.push_back({ L.Text(o.Why), T::Warn });
				for (const auto& [who, why] : o.Unfit)   // (who of the selection would not go, and why)
					lines.push_back({ L.Text("{0} will not go: {1}", who, why.rfind("in a ", 0) == 0 || why == "fleeing" || why == "on a raid" || why == "away from the camp" ? L.Text(why) : L.Line(why)), T::Warn });
				float tw = 0.0f, th = 0.0f;
				for (const auto& [text, colour] : lines) { const ImVec2 s = ImGui::CalcTextSize(text.c_str()); tw = std::max(tw, s.x); th += s.y + 2.0f; }
				const float cw = tw + 2.0f * T::Pad;
				bool outward = std::cos(a) >= -0.01f;
				if (outward && c.x + bubble + 8.0f + cw > right) outward = false;   // (never over the book: to the other side)
				ImVec2 min(outward ? c.x + bubble + 8.0f : c.x - bubble - 8.0f - cw, c.y - th * 0.5f - T::Pad * 0.5f);
				min.x = std::clamp(min.x, ox + 4.0f, std::max(ox + 4.0f, right - cw - 4.0f));
				const ImVec2 max(min.x + cw, min.y + th + T::Pad);
				fg->AddRectFilled(min, max, T::HidePanel, T::Radius);   // (solid: the world must not show through the words)
				T::Card(fg, min, max, o.Off ? T::Warn : T::Ochre);
				float y = min.y + T::Pad * 0.5f;
				for (const auto& [text, colour] : lines) { fg->AddText(ImVec2(min.x + T::Pad, y), colour, text.c_str()); y += ImGui::CalcTextSize(text.c_str()).y + 2.0f; }
			}
		}
		ImGui::End();
		ImGui::PopStyleVar();
	}

	CommandResult EditorApp::ColonyCommand(const std::vector<std::string>& a)
	{
		const std::string sub = a.empty() ? "status" : a[0];
		const Tribe* t = ColonyTribe();
		auto selection = [&]() { PruneColonySelection(); return "selected " + std::to_string(m_Colony.Selection.size()) + (m_Colony.Selection.empty() ? std::string() : ": " + Joined(m_Colony.Selection, ", ")); };
		auto list = [&]()
		{
			static const char* kKinds[] = { "none", "ground", "node", "own", "stranger", "animal", "site", "building" };
			std::string s = std::string("radial over ") + kKinds[static_cast<int>(m_Colony.Target.What)] + (m_Colony.Target.Name.empty() ? std::string() : " " + m_Colony.Target.Name)
				+ " at " + Num(m_Colony.Target.At.x) + " " + Num(m_Colony.Target.At.z) + ":";
			for (const RadialOption& o : RadialOptions(m_Colony.Target))
			{
				s += "\n  " + o.Id + " [" + o.Icon + "] " + o.Label + (o.Off ? " (off: " + o.Why + ")" : " -> " + Joined(o.Commands, "; "));
				for (const auto& [who, why] : o.Unfit) s += "; " + who + " will not go: " + why;
			}
			if (const int unknown = UnknownVerbs(t, m_Colony.Target.What); unknown > 0) s += "\n  unknown [?] " + std::to_string(unknown) + " to discover (does nothing)";   // T327
			return s;
		};
		if (sub == "status")
			return { true, std::string(ColonyScreen() ? "colony screen" : "not the colony's screen") + "; " + selection() + "; " + (m_Colony.Open ? list() : std::string("no radial open")) };
		if (sub == "tab" || sub == "work" || sub == "stock") return ColonyTabCommand(a);   // T308 (ColonyTabs.cpp)
		if (sub == "zone") return ZoneCommand(a);   // T281 (ColonyZones.cpp)
		if (sub == "works") return WorksCommand(a);   // (ColonyWorks.cpp)
		if (sub == "settle") return SettleCommand(a);   // nomad to settled (ColonySettle.cpp)
		if (sub == "map" || sub == "tutorial") return GuideCommand(a);
		if (sub == "codex") return CodexCommand(a);   // T413: the encyclopedia (ColonyCodex.cpp)
		if (sub == "links") { std::vector<std::string> b = a; b.insert(b.begin(), "codex"); return CodexCommand(b); }   // T421: `colony links [<where>]` = `colony codex links`
		if (sub == "panels") return PanelsCommand(a);   // QoL 2026-12-18 (T453): the panels moved by hand (ColonyTabs.cpp)
		if (sub == "techtip")   // QoL (T250): a technology's tooltip held open where it is drawn, as a hover (the captures)
		{
			if (a.size() < 2) return { false, "colony techtip <tech>|off" };
			m_TechHover = a[1] == "off" ? std::string() : a[1];
			return { true, m_TechHover.empty() ? std::string("techtip off") : "techtip " + m_TechHover + " held" };
		}
		if (sub == "camera") return ColonyCameraCommand(a);   // T409: the colony's one camera (ColonyCamera.cpp)   // the map, the markers, the places and the tutorial (ColonyGuide.cpp)
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		if (sub == "transplant") return TransplantCommand(a);   // T333
		if (sub == "demolish")   // D111: the sheet asks to confirm pulling the building down (its confirm queues `game demolish <building>`)
		{
			if (a.size() < 2) return { false, "colony demolish <building>|off" };
			std::string b = a[1];
			std::replace(b.begin(), b.end(), '_', ' ');
			m_Colony.Demolish = b == "off" ? std::string() : b;
			return { true, m_Colony.Demolish.empty() ? std::string("demolish: nothing to confirm") : "demolish: " + b + " asks to confirm" };
		}
		if (sub == "route") return RouteCommand(a);   // P3-U2: a person's last legs on the ground (ColonyHomes.cpp)
		if (sub == "seat") return ResearchSeatUiCommand(a);   // T412: the seats of a research station in its sheet (ColonyWorkshop.cpp)
		if (sub == "workshop") return WorkshopUiCommand(a);   // TL9: the lists of a workshop's sheet and of "Change post..." (ColonyWorkshop.cpp)
		if (sub == "research") return ResearchUiCommand(a);   // T382: what moves a technology on, as the Knowledge tab and the tree's card draw it (ResearchProgress.cpp)
		if (sub == "genes" || sub == "toolinfo" || sub == "card") return NumbersCommand(a);   // T427: what each gene does and how much better a tool is (ColonyNumbers.cpp)
		if (sub == "strip") return StripCommand(a);   // T408: the strip of people on the right (ColonyStrip.cpp)
		if (sub == "inventory") return InventoryCommand(a);   // T448: the clan's inventory (ColonyInventory.cpp)
		if (sub == "reach") return ReachUiCommand(a);   // T408: the work reach and what a house adds to it (ColonyStrip.cpp)
		if (sub == "select")
		{
			if (a.size() == 1) return { true, selection() };
			if (a[1] == "clear" || a[1] == "none") { m_Colony.Selection.clear(); if (t->FindMember(m_FreeSelected)) m_FreeSelected.clear(); return { true, selection() }; }
			if (a[1] == "box" && a.size() >= 6)   // a drag's box, in pixels of the viewport
			{
				const bool add = a.size() > 6 && a[6] == "add";
				ColonyBoxSelect({ std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr) }, { std::strtof(a[4].c_str(), nullptr), std::strtof(a[5].c_str(), nullptr) }, add);
				return { true, selection() };
			}
			const bool add = a[1] == "add";   // add <name>: as Shift+click (a second time takes it away)
			std::vector<std::string> names;
			for (size_t i = add ? 2 : 1; i < a.size(); ++i)
			{
				std::stringstream ss(a[i]);
				for (std::string n; std::getline(ss, n, ',');) if (!n.empty()) names.push_back(n);
			}
			if (!add) m_Colony.Selection.clear();
			for (const std::string& n : names)
			{
				const TribeMember* m = t->FindMember(n);
				if (!m || m->Dead || m->Player) return { false, n + " is nobody of your clan; " + selection() };
				const std::string before = m_FreeSelected;
				m_FreeSelected = n;
				ColonyClicked(before, true);
			}
			return { true, selection() };
		}
		// T371 (D90 B2): the [see] of a person's house and post, and a click on a dweller: the camera to a building (ringed for a few seconds) or to a
		// person ("_" for the spaces of a name)
		if (sub == "focus")
		{
			if (a.size() < 2) return { true, m_Colony.Flash.empty() ? std::string("nothing ringed") : "ringed: " + m_Colony.Flash };
			std::string name;
			for (size_t i = 1; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
			for (char& c : name) if (c == '_') c = ' ';
			glm::vec3 where(0.0f);
			const bool person = AnyMember(name) != nullptr;
			if (person) { if (!MemberWhere(name, where)) return { false, name + " is nowhere to be seen" }; }
			bool building = false;
			if (!person)
			{
				const EntityId id = m_SceneEditor.World().FindByName(name);
				const AbilitySystemComponent* asc = m_Gameplay.Find(name);
				building = asc && BuildingOf(*asc, m_Buildings.Defs);
				// (T409: the sheet of a node, a site or an animal sends the camera to it too, without the ring of a building)
				if (id == NullEntity || (!building && !(ColonyScreen() && asc))) return { false, "no building or person called " + name };
				where = glm::vec3(m_SceneEditor.World().WorldMatrix(id)[3]);
			}
			char x[32], z[32];
			std::snprintf(x, sizeof x, "%.2f", static_cast<double>(where.x));
			std::snprintf(z, sizeof z, "%.2f", static_cast<double>(where.z));
			// T409: on the colony's screen its orbit glides there (ObserverLookAt); elsewhere the game's overview, as before
			const CommandResult moved = ColonyScreen() ? ObserverLookAt({ where.x, where.z }) : Execute(std::string("camera game overview ") + x + " " + z + " 30");
			if (!moved.Ok) return { false, "the camera cannot go to " + name + ": " + moved.Message };
			if (building) { m_Colony.Flash = name; m_Colony.FlashUntil = ImGui::GetTime() + 4.0; }
			return { true, "camera to " + name + " at " + x + " " + z + (building ? "; ringed for 4 s" : std::string()) };
		}
		// T336 (L1): what a left click on a thing does, for a script: a node, a building, a site or an animal goes to the selection's sheet
		// ("_" for the spaces of its name, as the radial's targets); `off` lets it go (a person of the clan goes through `colony select`)
		if (sub == "inspect")
		{
			if (a.size() < 2) return { true, m_FreeSelected.empty() ? std::string("nothing inspected") : "inspecting " + m_FreeSelected };
			if (a[1] == "off" || a[1] == "clear") { if (!t->FindMember(m_FreeSelected)) m_FreeSelected.clear(); return { true, "nothing inspected" }; }
			std::string name;
			for (size_t i = 1; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
			for (char& c : name) if (c == '_') c = ' ';
			if (!m_Gameplay.Find(name)) return { false, "nothing called " + name + " can be inspected" };
			if (AnyMember(name)) return { false, name + " is a person: colony select " + name };
			m_Colony.Selection.clear();
			m_FreeSelected = name;
			return { true, "inspecting " + name };
		}
		if (sub == "radial")
		{
			if (a.size() == 1) return { m_Colony.Open, m_Colony.Open ? list() : std::string("no radial open") };
			if (a[1] == "off") { m_Colony.Open = false; return { true, "radial closed" }; }
			if (a[1] == "do" && a.size() > 2) return RunRadial(a[2]);
			if (a[1] == "hover") { m_Colony.Hover = a.size() > 2 ? a[2] : std::string(); return { true, m_Colony.Hover.empty() ? "no bubble held" : "bubble " + m_Colony.Hover + " held under the mouse" }; }
			RadialTarget target;
			if (a[1] == "ground" && a.size() >= 4)
			{
				const float x = std::strtof(a[2].c_str(), nullptr), z = std::strtof(a[3].c_str(), nullptr);
				target = RadialTargetOf("", glm::vec3(x, m_World.IsBuilt() ? m_World.GetTerrain().GetHeight(x, z) : 0.0f, z));
			}
			else if (a[1] == "at" && a.size() >= 4)   // a right click at a pixel of the viewport, as the mouse makes it
			{
				const glm::vec2 size(static_cast<float>(std::max(m_ViewportW, 1u)), static_cast<float>(std::max(m_ViewportH, 1u)));
				const Ray ray = ScreenRay(m_Camera, glm::vec2(std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr)) / size, size.x / size.y);
				glm::vec3 ground(0.0f);
				std::string picked = PickSelectable(ray);
				if (picked.empty()) picked = PickSceneryTree(ray);   // T410
				if (picked.empty() && !(m_World.IsBuilt() && GroundHit(m_World.GetTerrain(), ray, ground))) return { false, "nothing there" };
				target = RadialTargetOf(picked, ground);
			}
			else
			{
				std::string name;
				for (size_t i = 1; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
				for (char& c : name) if (c == '_') c = ' ';
				target = RadialTargetOf(name, glm::vec3(0.0f));
				if (target.What == RadialTarget::Kind::None) return { false, "nothing called " + name + " has a radial" };
			}
			OpenRadial(target);
			if (!m_Colony.Open) return { false, "nothing to do there" };
			return { true, list() };
		}
		return { false, "usage: colony status | select [<name[,name...]> | add <name> | box <x0> <y0> <x1> <y1> [add] | clear] | inspect <thing>|off | focus <building|person> | strip [on|off|status] | strip click|double <person> | reach [<building>] | route [<person> [on|off] | off] | radial [<target> | ground <x> <z> | at <px> <py> | do <id> | hover [id] | off] | tab [work|stock|field|clan|chronicle|board|sites|homes|research|relations|off] | zone start|point <x> <z>|undo|close|cancel|crop <crop|auto>|plan <plan>|confirm|select <id|off>|cursor <x> <z> | transplant <node>|to <x> <z>|cursor <x> <z>|off | workshop <building> assign|add|off|pick <p>|drop <p>|order <recipe> | workshop post <person> | work fold|unfold <category> | work step <person> <what> up|down | work reset <person> | stock pick|set|off ... | inventory [on|off|status|filter <kind>|search <text>|place <where>|...]" };
	}
	// ------------------------------------------------------------------ T333 (UI): the Transplant tool
	// The radial's bubble over a node (or the button of its sheet) runs `colony transplant <node>`: from then a left click on the ground runs
	// `colony transplant to <x> <z>`, which gives the order (`game transplant <node> to <x> <z>`: the nearest one free; with people selected,
	// `game order <them> transplant ...`). A right click or Esc drops it. Whether the node can be moved and the clan knows how is the game's
	// (GB/Game/Transplant.h, TechVerbs): the UI only asks the same to show the bubble, and shows the game's reply when it refuses.
	CommandResult EditorApp::TransplantCommand(const std::vector<std::string>& a)
	{
		ColonyUiState& c = m_Colony;
		const Tribe* t = ColonyTribe();
		if (!t) return { false, "no colony: director colony on, and a world with clans" };
		if (a.size() < 2) return { true, c.Transplant.empty() ? std::string("no transplant being placed") : "transplant " + c.Transplant + ": a click on the ground where it goes" };
		if (a[1] == "off")
		{
			c.Transplant.clear();
			c.TransplantReply.clear();
			c.TransplantHeld = false;
			return { true, "transplant dropped" };
		}
		if (a[1] == "cursor")   // where the mouse would be (the captures): the ring follows it
		{
			if (a.size() < 4) { c.TransplantHeld = false; return { true, "the transplant follows the mouse" }; }
			c.TransplantHeld = true;
			c.TransplantCursor = { std::strtof(a[2].c_str(), nullptr), std::strtof(a[3].c_str(), nullptr) };
			return { true, "transplant cursor at " + Num(c.TransplantCursor.x) + " " + Num(c.TransplantCursor.y) };
		}
		if (a[1] == "to")
		{
			if (c.Transplant.empty()) return { false, "no transplant being placed: colony transplant <node> first" };
			if (a.size() < 4) return { false, "usage: colony transplant to <x> <z>" };
			PruneColonySelection();
			const std::string node = Word(c.Transplant), where = " to " + a[2] + " " + a[3];
			const std::string command = c.Selection.empty() ? "game transplant " + node + where : "game order " + Joined(c.Selection, ",") + " transplant " + node + where;
			const CommandResult r = Execute(command);
			c.TransplantReply = r.Message;
			c.TransplantFailed = !r.Ok;
			if (r.Ok) { c.Transplant.clear(); c.TransplantHeld = false; }
			return { r.Ok, command + " -> " + r.Message };
		}
		std::string name;
		for (size_t i = 1; i < a.size(); ++i) name += (name.empty() ? "" : " ") + a[i];
		for (char& ch : name) if (ch == '_') ch = ' ';
		const ResourceNodeDef* def = Transplant::DefOf(*t, name);
		if (!def) return { false, name + " cannot be transplanted" };
		if (!TechVerbs::Knows(*t, def->Transplant.Verb)) return { false, "the clan does not know how to " + def->Transplant.Verb };
		c.Transplant = name;
		c.TransplantReply.clear();
		c.TransplantFailed = false;
		c.Open = false;
		return { true, "transplant " + name + ": a click on the ground where it goes (colony transplant to <x> <z>)" };
	}

	void EditorApp::DrawTransplantWorld(float ox, float oy, float w, float h)
	{
		namespace T = GameTheme;
		ColonyUiState& c = m_Colony;
		if (c.Transplant.empty()) return;
		const EntityWorld& world = m_SceneEditor.World();
		const EntityId id = world.FindByName(c.Transplant);
		if (id == NullEntity || !m_Gameplay.Find(c.Transplant)) { c.Transplant.clear(); return; }
		const Lang& L = m_Lang;
		const ImGuiIO& io = ImGui::GetIO();
		const glm::vec2 size(w, h), mouse(io.MousePos.x - ox, io.MousePos.y - oy);
		const glm::mat4 viewProj = m_Camera.GetProjection(w / std::max(h, 1.0f)) * m_Camera.GetView();
		ImDrawList* dl = ImGui::GetWindowDrawList();   // (the viewport: under the cards)
		auto screen = [&](const glm::vec3& p, ImVec2& s) { glm::vec2 v; if (!ProjectToScreen(viewProj, p, size, v)) return false; s = ImVec2(ox + v.x, oy + v.y); return true; };
		const bool ground = m_World.IsBuilt();
		auto height = [&](float x, float z) { return ground ? m_World.GetTerrain().GetHeight(x, z) : 0.0f; };
		// where it would go: the held cursor (a script), else the ground under the mouse
		glm::vec3 to(0.0f);
		bool hit = false;
		if (c.TransplantHeld) { to = glm::vec3(c.TransplantCursor.x, height(c.TransplantCursor.x, c.TransplantCursor.y), c.TransplantCursor.y); hit = true; }
		else if (m_ViewportHovered && ground) hit = GroundHit(m_World.GetTerrain(), ScreenRay(m_Camera, mouse / size, w / std::max(h, 1.0f)), to);
		// a ring on the ground round where it is and where it would go, and a dashed line between them
		auto ring = [&](const glm::vec3& at, float r, ImU32 colour)
		{
			ImVec2 pts[28];
			for (int i = 0; i < 28; ++i)
			{
				const float an = 6.2831853f * static_cast<float>(i) / 28.0f, x = at.x + r * std::cos(an), z = at.z + r * std::sin(an);
				if (!screen(glm::vec3(x, height(x, z) + 0.08f, z), pts[i])) return;
			}
			dl->AddConvexPolyFilled(pts, 28, T::Faded(colour, 0.16f));
			dl->AddPolyline(pts, 28, T::Outline, ImDrawFlags_Closed, 4.5f);
			dl->AddPolyline(pts, 28, colour, ImDrawFlags_Closed, 2.5f);
		};
		const glm::vec3 from(world.WorldMatrix(id)[3]);
		ring(from, 0.9f, T::Faded(T::Ochre, 0.7f));
		if (hit)
		{
			ring(to, 0.9f, T::Ochre);
			ImVec2 a, b;
			if (screen(from + glm::vec3(0.0f, 0.1f, 0.0f), a) && screen(to + glm::vec3(0.0f, 0.1f, 0.0f), b))
			{
				const float len = std::hypot(b.x - a.x, b.y - a.y);
				for (float s = 0.0f; s < len; s += 12.0f)
				{
					const float e = std::min(s + 7.0f, len);
					dl->AddLine(ImVec2(a.x + (b.x - a.x) * s / len, a.y + (b.y - a.y) * s / len), ImVec2(a.x + (b.x - a.x) * e / len, a.y + (b.y - a.y) * e / len), T::Ochre, 2.0f);
				}
			}
		}
		// the clicks: left on the ground places it, right drops it (neither while the mouse is over a panel)
		if (m_ViewportHovered && !c.TransplantHeld)
		{
			if (ImGui::IsMouseClicked(0) && hit) m_UiCommands.push_back("colony transplant to " + Num(to.x) + " " + Num(to.z));
			else if (ImGui::IsMouseClicked(1)) m_UiCommands.push_back("colony transplant off");
		}
		// the hint, under the bar in the middle: what to do, and the game's reply when it refused
		const std::string what = L.Text("Transplant {0}", Lang::Cap(L.Entity(c.Transplant)));
		const std::string how = L.Text("A click on the ground where it goes; right click or Esc: leave it");
		ImGui::SetNextWindowPos(ImVec2(ox + w * 0.5f, m_Observer.BarBottom + T::Gap), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
		const ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
			| ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoInputs;
		const T::Scope theme;
		if (ImGui::Begin("Transplant##colony", nullptr, flags))
		{
			const float lh = ImGui::GetTextLineHeight();
			const ImVec2 at = ImGui::GetCursorScreenPos();
			ImGui::Dummy(ImVec2(lh * 2.0f, lh * 2.0f));
			glm::vec2 uv0, uv1;
			if (IconUv("sow", uv0, uv1)) ImGui::GetWindowDrawList()->AddImage(TextureOf(*m_IconTexture), at, ImVec2(at.x + lh * 2.0f, at.y + lh * 2.0f), ImVec2(uv0.x, uv0.y), ImVec2(uv1.x, uv1.y));
			ImGui::SameLine(0.0f, 8.0f);
			ImGui::BeginGroup();
			ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Ochre), "%s", what.c_str());
			ImGui::TextDisabled("%s", how.c_str());
			if (c.TransplantFailed && !c.TransplantReply.empty()) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(T::Warn), "%s", Lang::Cap(L.Line(c.TransplantReply)).c_str());
			ImGui::EndGroup();
		}
		ImGui::End();
	}
}
