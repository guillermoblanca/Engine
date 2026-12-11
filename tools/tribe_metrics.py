#!/usr/bin/env python3
"""Measures the class Tribe for the T10 plan (documentation/02_tecnico/arquitectura/TRIBE_REFACTOR.md, sections 2 and 7).

Read only; the standard library only; run it from a file with `python -I`:

  tribe_metrics.py defs      [--root ENGINE] [--list]   every Tribe::X( definition and its extent by braces: the table of section 2.1
  tribe_metrics.py coupling  [--root ENGINE]            per group (the file a method is defined in): the m_* fields each group names and
                                                        the calls to the methods of other groups (sections 2.2 and 2.3)
  tribe_metrics.py friends   [--root ENGINE] [--detail] for each `friend class` of Tribe: the private members it names (fields m_* and private
                                                        methods and types) and how often, the public parts it uses, and its class:
                                                        (a) only the shared core, (b) also the state of a given group
  tribe_metrics.py users     [--root ENGINE]            the files outside the class that use Tribe, and the calls to its API per zone (section 2.4)

ENGINE is the repo `Engine/` (default: the parent of this tools/ folder). Comments and string literals are blanked before anything is
counted, so a name in a comment does not count. The counts are textual (names, not a compiler's view): good to rank and to compare
two commits, not exact to the unit.
"""
import argparse, os, re, sys
from collections import Counter, defaultdict

GAME = os.path.join("Engine", "src", "GB", "Game")

# The files that define methods of Tribe, and their group (the name the doc uses).
GROUPS = {
    "Tribe.cpp": "Core", "Settlement.cpp": "Settlement", "TribeSocial.cpp": "Social", "TribeConflict.cpp": "Conflict",
    "TribeEconomy.cpp": "Economy", "TribePlayer.cpp": "Player", "TribeExplore.cpp": "Explore", "TribeWork.cpp": "Work",
    "Trails.cpp": "Trails", "TribeSociety.cpp": "Society", "TribeTelemetry.cpp": "Telemetry", "TribeNeeds.cpp": "DataNeeds",
    "TribeHistory.cpp": "History", "TribeLeap.cpp": "Leap", "TribeClans.cpp": "Clans",
}
ROLE = {
    "Tribe.cpp": "core: loop, perception, needs, decision, save", "Settlement.cpp": "settlement, households, goals",
    "TribeSocial.cpp": "social life", "TribeConflict.cpp": "conflict, hunt, raid", "TribeEconomy.cpp": "production, deposits, fields, hauling",
    "TribePlayer.cpp": "the player in the clan", "TribeExplore.cpp": "regions, expeditions, migration", "TribeWork.cpp": "trades, board, Maslow",
    "Trails.cpp": "trails (the rest is TrailState)", "TribeSociety.cpp": "society days, births", "TribeTelemetry.cpp": "telemetry",
    "TribeNeeds.cpp": "needs of the packs (V5)", "TribeHistory.cpp": "world history (V1, V2)", "TribeLeap.cpp": "leap of years (V6)",
    "TribeClans.cpp": "what ClanWorld asks",
}

# The shared core (what every component may read through TribeContext), split as the order of K-re asks: members, store, time, log,
# objects (the world) and knowledge; plus what the doc already puts in that core: the job board (section 1), combat* and regions*
# (TribeWorldRefs, section 3.3), the clan's memory, the society and the Placements service (TribeContext and ITribeServices, 3.3).
CORE_FIELDS = {
    "members": ["m_Members", "m_Claims", "m_Cursor", "m_PosCache", "m_CacheEntities", "m_Runtimes"],
    "store": ["m_Store", "m_Fire", "m_WasBurning"],
    "time": ["m_Time", "m_Clock", "m_ClockSet"],
    "log": ["m_Log", "m_Chronicle", "m_History", "m_HistoryClan", "m_Telemetry", "m_TelemetryClan"],
    "objects": ["m_Entities", "m_Gameplay", "m_Items", "m_Recipes", "m_Defs", "m_InteractiveDefs", "m_Buildings", "m_Ground",
                "m_DigWell", "m_KnowsTech", "m_Scenery", "m_Combat", "m_Regions"],
    "knowledge": ["m_Knowledge"],
    "context": ["m_Clan", "m_Society"],
    "board": ["m_Board"],
}
# The private methods that are services of the core (ITribeServices, section 3.3) or its journal and knowledge.
CORE_METHODS = {
    "members": ["Where", "IsBusy", "HasFailed", "WhyFailed", "Run", "Order", "Steer", "IndexOf", "MemberNamed", "SetDetail"],
    "store": ["FoodIn", "FirstFood", "FoodToEat", "StoreSlots", "CampSpot", "FireSpot", "FirePos", "StandingSpot", "Burnable"],
    "time": ["Day"],
    "log": ["Say", "TellClan", "Chronicled", "EmitEvent", "TrailNote", "ClanEvent"],
    "knowledge": ["ClanKnows", "ClanKnowsTech", "ClanKnowsBuilding", "KnowledgeView", "Tell", "Witnessed"],
    "context": ["RoleWeight", "IsChild", "WorkPace", "Placements", "ForgetPlacements", "Placed", "PlacedList"],
}
# The coordinator's own steps: a friend that calls them drives a member's turn (a group of its own, not the core).
COORDINATOR = ["Decide", "Execute", "Finish"]
# The private fields of each group (section 2.2), for the friends' class (b). The colony slots are found by their type (a friend's own class).
FIELD_GROUPS = {
    "Perception": ["m_Sights", "m_SightIndex", "m_Occluders", "m_OccGrid", "m_SightCells", "m_AgentCells", "m_SightSystems", "m_NodeSights",
                   "m_SightsRevision", "m_SightsWorld", "m_SightsMissing", "m_SightSet", "m_OccBuilt", "m_SightsTime", "m_ByKind", "m_Sounds",
                   "m_Searches", "m_HomeTimer", "m_HomeKnown"],
    "Clock": ["m_Think", "m_NeedTimer", "m_UpkeepTimer", "m_SpoilTimer", "m_LodTimer", "m_ThinkBudget", "m_Viewer", "m_HasViewer"],
    "Observers": ["m_TelemetryEvery", "m_TelemetryNext", "m_TelemetryRelationsNext", "m_TelemetryLast", "m_TelemetryKnown", "m_Cost",
                  "m_CostTotalMs", "m_CostPeakMs", "m_CostTicks"],
    "Work": ["m_BoardTimer", "m_ReviewTimer", "m_Apprentices"],
    "Economy": ["m_Econ", "m_Plan", "m_Demand", "m_SiteDemandSet", "m_Stations", "m_FoodBy", "m_LastWorker"],
    "Settlement": ["m_PlanTimer", "m_Placed", "m_PlacedAt", "m_PlacedSystems", "m_PlacedOut", "m_Updating", "m_Announced", "m_SiteWaiting",
                   "m_NoPlace", "m_Households", "m_Homes", "m_Upgrades", "m_Culture", "m_RanksReached"],
    "Explore": ["m_Explore", "m_Height", "m_SiteChooser"],
    "Society": ["m_CampTimer", "m_Spawner", "m_NameTaken", "m_Leaping", "m_LeapCap"],
    "Social": ["m_Social"],
    "Conflict": ["m_Hostility", "m_ClanName", "m_Conflict", "m_Animals"],
    "Player": ["m_Players"],
    "Trails": ["m_Trails", "m_TrailNav"],
    "Outside": ["m_Outside"],
    "Colony": ["m_PlayerClan", "m_Shore", "m_Meals"],
}
# Private methods of Tribe.cpp that are not the core's services: their own group (the rest of Tribe.cpp is BasicLife, the core's own life).
CORE_FILE_GROUPS = {
    "Perception": ["RefreshSights", "Look", "Listen", "Share", "KnowHome", "ScanMemory", "WhyNot"],
}
PRIVATE_TYPES = {"Sight": "Perception", "Nearest": "Perception", "Placed": "context", "PlacedList": "context", "Animal": "Conflict"}

KEYWORDS = {"if", "for", "while", "switch", "return", "sizeof", "static_cast", "const_cast", "reinterpret_cast", "dynamic_cast", "catch",
            "decltype", "alignof", "noexcept", "assert", "defined", "operator", "new", "delete", "throw", "typeid"}


def strip(text):
    """Comments and string or char literals blanked (newlines kept, so line numbers hold)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c == "/" and i + 1 < n and text[i + 1] == "/":
            j = text.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i)); i = j
        elif c == "/" and i + 1 < n and text[i + 1] == "*":
            j = text.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in text[i:j])); i = j
        elif c == "R" and i + 2 < n and text[i + 1] == '"':   # raw string R"d( ... )d"
            k = text.find("(", i + 2)
            delim = text[i + 2:k]
            j = text.find(")" + delim + '"', k)
            j = n if j < 0 else j + len(delim) + 2
            out.append('""' + "".join(ch if ch == "\n" else " " for ch in text[i + 2:j])); i = j
        elif c in "\"'":
            if c == "'" and i > 0 and (text[i - 1].isalnum()):   # digit separator 1'000
                out.append(c); i += 1; continue
            j = i + 1
            while j < n and text[j] != c:
                if text[j] == "\\": j += 1
                if j < n and text[j] == "\n": break
                j += 1
            out.append(c + " " * (j - i - 1) + (c if j < n else "")); i = j + 1
        else:
            out.append(c); i += 1
    return "".join(out)


def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def line_of(text, pos):
    return text.count("\n", 0, pos) + 1


def match_close(s, i, open_ch, close_ch):
    depth = 0
    while i < len(s):
        if s[i] == open_ch: depth += 1
        elif s[i] == close_ch:
            depth -= 1
            if depth == 0: return i
        i += 1
    return -1


def top_level_mask(s):
    """For each offset: True when every brace around it is a namespace's (where a method can be defined)."""
    mask = bytearray(len(s))
    stack = []
    nonns = 0
    for i, c in enumerate(s):
        if c == "{":
            ns = re.search(r"namespace(\s+\w+)?\s*$", s[max(0, i - 80):i]) is not None
            stack.append(ns)
            if not ns: nonns += 1
        elif c == "}":
            if stack and not stack.pop(): nonns -= 1
        mask[i] = 1 if nonns == 0 else 0
    return mask


def definitions(s, cls):
    """The definitions `cls::Name(...) ... { body }` at namespace level: (name, start offset, body open, body close)."""
    mask = top_level_mask(s)
    out = []
    for mt in re.finditer(r"(?<![\w.>:])" + cls + r"::(~?\w+)\s*\(", s):
        if not mask[mt.start()]: continue
        close = match_close(s, mt.end() - 1, "(", ")")
        if close < 0: continue
        j = close + 1
        # qualifiers, then an initializer list or the body
        while j < len(s):
            m2 = re.match(r"\s*(const|noexcept|override|final|->\s*[\w:<>,\s\*&]+?(?=[{;]))?", s[j:])
            j += m2.end()
            if not m2.group(1): break
        while j < len(s) and s[j].isspace(): j += 1
        if j >= len(s) or s[j] == ";" or s[j] == "=" or s[j] == ",": continue
        if s[j] == ":" and s[j:j + 2] != "::":
            j += 1
            while True:
                m3 = re.match(r"\s*[\w:<>]+\s*", s[j:])
                if not m3: break
                j += m3.end()
                if j < len(s) and s[j] in "({":
                    j = match_close(s, j, s[j], ")" if s[j] == "(" else "}") + 1
                m4 = re.match(r"\s*,", s[j:])
                if m4: j += m4.end(); continue
                break
            while j < len(s) and s[j].isspace(): j += 1
        if j >= len(s) or s[j] != "{": continue
        end = match_close(s, j, "{", "}")
        if end < 0: continue
        out.append((mt.group(1), mt.start(), j, end))
    return out


class Source:
    def __init__(self, root):
        self.root = root
        self.game = os.path.join(root, GAME)
        self.header = strip(read(os.path.join(self.game, "Tribe.h")))
        self.parse_header()
        self.defs = []   # (file, group, name, start line, end line, body lines, body text)
        self.files = {}
        for f in GROUPS:
            raw = read(os.path.join(self.game, f))
            s = strip(raw)
            self.files[f] = (raw.count("\n") + (0 if raw.endswith("\n") else 1), s)
            for name, start, op, end in definitions(s, "Tribe"):
                a, b = line_of(s, start), line_of(s, end)
                self.defs.append((f, GROUPS[f], name, a, b, b - a + 1, s[op:end + 1]))
        self.method_group = defaultdict(set)
        for f, g, name, *_ in self.defs:
            self.method_group[name].add(g)
        for name in self.inline_methods:
            if name not in self.method_group: self.method_group[name].add("Core")

    def parse_header(self):
        s = self.header
        m = re.search(r"\n\tclass Tribe\s*\n\t\{", s)
        self.class_start = line_of(s, m.start() + 1)
        end = match_close(s, m.end() - 1, "{", "}")
        self.class_end = line_of(s, end)
        body = s[m.end():end]
        lines = body.split("\n")
        first = self.class_start + 1
        self.friends = re.findall(r"friend class (\w+);", body)
        self.private_fields, self.private_methods, self.public_names, self.field_type = {}, {}, set(), {}
        self.inline_methods = set()
        section, self.private_line = "private", None
        for k, ln in enumerate(lines):
            no = first + k
            t = ln.strip()
            if t in ("public:", "private:", "protected:"):
                section = t[:-1]
                if section == "private" and self.private_line is None: self.private_line = no
                continue
            if not ln.startswith("\t\t") or ln.startswith("\t\t\t") or not t or t.startswith(("friend", "}", "{", "struct", "using")):
                continue
            fm0 = re.search(r"\bm_\w+", t)
            if fm0:   # a field when its first m_ name comes before any '(' outside the template arguments (std::function<float(float)> m_X;)
                prefix, depth, flat = t[:fm0.start()], 0, []
                for ch in prefix:
                    if ch == "<": depth += 1
                    elif ch == ">": depth = max(0, depth - 1)
                    elif depth == 0: flat.append(ch)
                is_field = "(" not in "".join(flat) and "{" not in prefix
            else:
                is_field = False
            mm = None if is_field else re.match(r"(?:static\s+|virtual\s+|mutable\s+|const\s+|inline\s+)*([\w:<>,\s\*&]+?)\s*[\*&]?\s*\b(~?\w+)\s*\(", t)
            if mm and mm.group(2) not in KEYWORDS and "=" not in t[:mm.start(2)]:
                name = mm.group(2)
                if "{" in t[mm.end():]: self.inline_methods.add(name)
                if section == "private": self.private_methods.setdefault(name, no)
                else: self.public_names.add(name)
                continue
            for fm in re.finditer(r"\b(m_\w+|[A-Z]\w*)\s*(?:\{[^}]*\})?\s*(?:=[^,;]*)?\s*[,;]", t):
                name = fm.group(1)
                if section == "private" and name.startswith("m_"):
                    self.private_fields.setdefault(name, no)
                    tm = re.match(r"(?:mutable\s+|const\s+)*([\w:]+)", t)
                    if tm: self.field_type[name] = tm.group(1)
                elif section == "public" and not name.startswith("m_"):
                    self.public_names.add(name)
        self.public_names -= {"Tribe"}


# ------------------------------------------------------------------ defs
def cmd_defs(src, args):
    print(f"Tribe.h: {src.files_h_lines()} lines; class Tribe at lines {src.class_start}-{src.class_end}; private from {src.private_line}")
    print(f"friend classes: {len(src.friends)}; private fields: {len(src.private_fields)}; private methods: {len(src.private_methods)}; "
          f"public names: {len(src.public_names)}")
    print()
    print(f"{'file':<20} {'lines':>6} {'methods':>8} {'body':>6}  group")
    rows = []
    for f in GROUPS:
        ds = [d for d in src.defs if d[0] == f]
        rows.append((f, src.files[f][0], len(ds), sum(d[5] for d in ds)))
    rows.sort(key=lambda r: -r[3])
    hl = src.files_h_lines()
    tot_l, tot_m, tot_b = hl, 0, 0
    print(f"{'Tribe.h':<20} {hl:>6} {'-':>8} {'-':>6}  types and class")
    for f, n, m, b in rows:
        print(f"{f:<20} {n:>6} {m:>8} {b:>6}  {ROLE[f]}")
        tot_l += n; tot_m += m; tot_b += b
    print(f"{'TOTAL':<20} {tot_l:>6} {tot_m:>8} {tot_b:>6}")
    # the class's own lines: the header, the whole Tribe*.cpp and the Tribe part of Settlement.cpp and Trails.cpp
    own = hl
    for f, n, m, b in rows:
        own += b if f in ("Settlement.cpp", "Trails.cpp") else n
    print()
    for f in ("Settlement.cpp", "Trails.cpp"):
        n = src.files[f][0]
        b = sum(d[5] for d in src.defs if d[0] == f)
        print(f"{f}: {b} lines are methods of Tribe, {n - b} are not (free functions, other classes, includes, comments)")
    print(f"class lines (Tribe.h + Tribe*.cpp + the Tribe part of Settlement.cpp and Trails.cpp): {own}")
    big = sorted(src.defs, key=lambda d: -d[5])[:12]
    print()
    print("largest methods:")
    for d in big:
        print(f"  {d[2]:<24} {d[0]}:{d[3]}-{d[4]}  {d[5]} lines")
    if args.list:
        print()
        for d in sorted(src.defs, key=lambda d: (d[0], d[3])):
            print(f"  {d[0]}:{d[3]}-{d[4]}  {d[2]}  ({d[5]})")


def files_h_lines(self):
    raw = read(os.path.join(self.game, "Tribe.h"))
    return raw.count("\n") + (0 if raw.endswith("\n") else 1)


Source.files_h_lines = files_h_lines


# ------------------------------------------------------------------ coupling
def names_called(body):
    return set(m.group(1) for m in re.finditer(r"(?<![\w.:>])(?:this->)?(~?\w+)\s*\(", body))


def cmd_coupling(src, args):
    fields = set(src.private_fields)
    field_groups = defaultdict(Counter)   # field -> group -> methods naming it
    calls = defaultdict(Counter)          # caller group -> callee group -> (caller method, callee method) pairs
    pairs = defaultdict(set)
    for f, g, name, a, b, n, body in src.defs:
        for fld in set(re.findall(r"\bm_\w+\b", body)) & fields:
            field_groups[fld][g] += 1
        for callee in names_called(body):
            for cg in src.method_group.get(callee, ()):
                if cg != g: pairs[(g, cg)].add((name, callee))
    for (g, cg), ps in pairs.items():
        calls[g][cg] = len(ps)
    print("fields: the groups whose methods name each private field (methods per group)")
    for fld in sorted(fields, key=lambda x: src.private_fields[x]):
        gs = field_groups.get(fld)
        line = f"Tribe.h:{src.private_fields[fld]}"
        if not gs:
            print(f"  {fld:<26} {line:<14} 0 groups (not named by Tribe's methods; a friend or the header may use it)")
            continue
        print(f"  {fld:<26} {line:<14} {len(gs):>2} groups: " + ", ".join(f"{k} {v}" for k, v in gs.most_common()))
    print()
    print("calls between groups: distinct (caller method, callee method) pairs")
    order = sorted(calls, key=lambda g: -sum(calls[g].values()))
    for g in order:
        core = calls[g].get("Core", 0)
        rest = ", ".join(f"{k} {v}" for k, v in calls[g].most_common() if k != "Core")
        print(f"  {g:<11} -> Core {core:>3}; {rest}")
    print()
    tot = sum(sum(c.values()) for c in calls.values())
    print(f"TOTAL pairs between groups: {tot}; fields named by 10 or more groups: "
          + ", ".join(f for f in sorted(field_groups) if len(field_groups[f]) >= 10))


# ------------------------------------------------------------------ friends
def friend_units(src, cls):
    """The code of a friend: its header (inline bodies) and the bodies of cls::X( definitions in GB/Game/*.cpp."""
    units = []
    h = os.path.join(src.game, cls + ".h")
    if os.path.exists(h):
        units.append((cls + ".h", strip(read(h))))
    for f in sorted(os.listdir(src.game)):
        if not f.endswith(".cpp"): continue
        s = strip(read(os.path.join(src.game, f)))
        if cls + "::" not in s: continue
        for name, start, op, end in definitions(s, cls):
            units.append((f"{f}:{line_of(s, start)}", s[start:end + 1]))
    return units


def classify_private(src, name, own_fields):
    """(kind, group) of a private name of Tribe."""
    for grp, names in CORE_FIELDS.items():
        if name in names: return "core", grp
    for grp, names in CORE_METHODS.items():
        if name in names: return "core", grp
    if name in COORDINATOR: return "group", "Coordinator"
    if name in own_fields: return "colony", "own"
    t = src.field_type.get(name)
    if t in src.friends: return "colony", t
    for grp, names in FIELD_GROUPS.items():
        if name in names: return ("colony", grp) if grp == "Colony" else ("group", grp)
    if name in PRIVATE_TYPES: return "group", PRIVATE_TYPES[name]
    for grp, names in CORE_FILE_GROUPS.items():
        if name in names: return "group", grp
    gs = src.method_group.get(name)
    if gs:
        g = sorted(gs)[0]
        return "group", ("BasicLife" if g == "Core" else g)
    return "group", "?"


def cmd_friends(src, args):
    privates = set(src.private_fields) | set(src.private_methods) | set(PRIVATE_TYPES)
    print(f"{len(src.friends)} friend classes in Tribe.h:{src.class_start}; {len(src.private_fields)} private fields, "
          f"{len(src.private_methods)} private methods")
    summary = []
    for cls in src.friends:
        units = friend_units(src, cls)
        own = [f for f, t in src.field_type.items() if t == cls]
        priv, pub = Counter(), Counter()
        lines = 0
        for where, text in units:
            lines += text.count("\n") + 1
            recv = set(re.findall(r"\bTribe\s*(?:const\s*)?[&*]\s*(\w+)", text)) | set(re.findall(r"\bTribe\s*(?:const\s*)?&\s*(\w+)\s*=", text))
            recv -= {"operator"}
            for r in recv:
                for m in re.finditer(r"(?<![\w.])" + re.escape(r) + r"\s*(?:\.|->)\s*(\w+)", text):
                    nm = m.group(1)
                    (priv if nm in privates else pub)[nm] += 1
            for m in re.finditer(r"\bTribe::(\w+)\b", text):
                if m.group(1) in PRIVATE_TYPES: priv[m.group(1)] += 1
        kinds = defaultdict(Counter)
        for nm, c in priv.items():
            kind, grp = classify_private(src, nm, own)
            kinds[(kind, grp)][nm] += c
        groups = sorted({g for (k, g) in kinds if k == "group"})
        colony = sorted({g for (k, g) in kinds if k == "colony" and g != "own"})
        # (a) only the shared core (and colony slots, its own or another friend's); (b) also the state or the methods of a group
        cls_ab = "b" if groups else "a"
        summary.append((cls, cls_ab, groups, colony, sum(priv.values()), len(priv), sum(pub.values()), len(pub), own, lines, len(units)))
        print()
        print(f"== {cls}  ({len(units)} units, {lines} lines; own slot: {', '.join(own) or 'none'})  class ({cls_ab})"
              + (f": {', '.join(groups)}" if groups else ""))
        print(f"   private: {sum(priv.values())} uses of {len(priv)} names; public: {sum(pub.values())} uses of {len(pub)} names")
        for (kind, grp), cnt in sorted(kinds.items(), key=lambda kv: (["core", "colony", "group"].index(kv[0][0]), kv[0][1])):
            print(f"   {kind:<6} {grp:<18} " + ", ".join(f"{k} {v}" for k, v in cnt.most_common()))
        if pub:
            top = pub.most_common(None if args.detail else 10)
            print(f"   public           " + ", ".join(f"{k} {v}" for k, v in top) + ("" if args.detail or len(pub) <= 10 else ", ..."))
    print()
    print(f"{'friend':<20} {'cls':<5} {'priv':>5} {'names':>5} {'pub':>5}  {'groups beyond the core':<40} other friends' slots")
    for cls, ab, groups, extra, pu, pn, bu, bn, own, lines, nu in summary:
        print(f"{cls:<20} {'(' + ab + ')':<5} {pu:>5} {pn:>5} {bu:>5}  {', '.join(groups) or '-':<40} {', '.join(extra) or '-'}")
    print()
    for ab in ("a", "b"):
        names = [s[0] for s in summary if s[1] == ab]
        print(f"({ab}): {len(names)}  {', '.join(names)}")
    print(f"TOTAL: {len(summary)} friends; private uses {sum(s[4] for s in summary)}, public uses {sum(s[6] for s in summary)}")


# ------------------------------------------------------------------ users
def cmd_users(src, args):
    root = src.root
    own = {os.path.normpath(os.path.join(src.game, f)) for f in list(GROUPS) + ["Tribe.h"]}
    skip = {os.path.normpath(os.path.join(root, "Editor", "src", "EditorGameplay.cpp"))}
    zones = [("Engine", os.path.join(root, "Engine", "src")), ("Editor", os.path.join(root, "Editor", "src")),
             ("Sim", os.path.join(root, "Sim", "src")), ("tests", os.path.join(root, "tests"))]
    api = src.public_names
    per_zone = defaultdict(lambda: [0, 0, Counter()])
    friends = set(src.friends)
    for zone, base in zones:
        for d, _, fs in os.walk(base):
            for f in fs:
                if not f.endswith((".cpp", ".h")): continue
                p = os.path.normpath(os.path.join(d, f))
                if p in own or p in skip: continue
                s = strip(read(p))
                if not (re.search(r"\bTribe\b", s) or "GB/Game/Tribe.h" in read(p)): continue
                cls = os.path.splitext(f)[0]
                key = zone if zone != "Engine" else ("Engine (friends)" if cls in friends else "Engine")
                per_zone[key][0] += 1
                for m in re.finditer(r"(?:\.|->)\s*(\w+)\s*\b", s):
                    if m.group(1) in api:
                        per_zone[key][1] += 1
                        per_zone[key][2][m.group(1)] += 1
    print("files outside the class that name Tribe in code or include Tribe.h (without Editor/src/EditorGameplay.cpp, not built)")
    tot_f = tot_c = 0
    for zone in ("Engine", "Engine (friends)", "Editor", "Sim", "tests"):
        n, c, top = per_zone.get(zone, [0, 0, Counter()])
        tot_f += n; tot_c += c
        print(f"  {zone:<17} {n:>3} files  {c:>5} calls  {len(top):>3} names   " + ", ".join(f"{k} {v}" for k, v in top.most_common(8)))
    print(f"TOTAL: {tot_f} files, {tot_c} calls to the public API (textual: .Name and ->Name of a public name of Tribe)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("command", choices=["defs", "coupling", "friends", "users"])
    ap.add_argument("--root", default=os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    ap.add_argument("--list", action="store_true", help="defs: every definition with its lines")
    ap.add_argument("--detail", action="store_true", help="friends: every public name, not the first ten")
    args = ap.parse_args()
    src = Source(os.path.abspath(args.root))
    {"defs": cmd_defs, "coupling": cmd_coupling, "friends": cmd_friends, "users": cmd_users}[args.command](src, args)


if __name__ == "__main__":
    sys.exit(main())
