# The Mediterranean palette of diseno-elementos.md 2 (+ the few shades added for phase 1, named and justified), and the inc_ materials.
def lin(h):
    h = h.lstrip('#')
    out = []
    for i in (0, 2, 4):
        c = int(h[i:i + 2], 16) / 255.0
        out.append(round(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4, 3))
    return out

PALETTE = {
    "#14608A": "Azul mar profundo",
    "#2FA8A0": "Turquesa cala",
    "#EFE3C2": "Arena blanca",
    "#D8CDB4": "Caliza",
    "#F7F3E8": "Cal blanca",
    "#C05B2E": "Terracota",
    "#A9714B": "Arcilla cruda",
    "#7A5230": "Pino tronco",
    "#C89B62": "Madera clara",
    "#3E6B3A": "Verde pino",
    "#7D8C4F": "Verde olivo",
    "#D9A83C": "Trigo dorado",
    "#B87333": "Cobre",
    "#4FA08A": "Verde cardenillo",
    "#9C7A3C": "Bronce",
    "#4A4D52": "Hierro",
    "#C2187A": "Buganvilla",
    "#2E5E8C": "Azul contraventana",
    "#FF8A3C": "Fuego",
    "#FF5A26": "Brasa",
    # added in phase 1 (diseno-elementos.md names them without a hex, or a placeholder needs the shade)
    "#2F4F2C": "Verde cipres (3.2: cono verde oscuro)",
    "#BFA25A": "Hierba seca (3.2: esparto, conos de hierba seca)",
    "#2B2622": "Hueco oscuro (bocas de horno, banda de cinta, sombra interior)",
    "#6B4A32": "Cuero (3.4: fuelle de cuero)",
    "#6E4B32": "Tierra labrada (3.2: campo de trigo)",
    "#7A3B26": "Veta de hierro (3.2: hierro rojizo oscuro)",
    "#B9BDC0": "Estano (3.2: gris claro)",
    "#5E6E80": "Silex (3.2: gris azulado)",
    "#C68E6A": "Piel (la mano en primera persona)",
    "#9C7A58": "Tierra pisada (el suelo de los patios, como los caminos)",
    "#9A9488": "Piedra gris (rocas viejas, la boca de la mina: la caliza al sol sale blanca)",
    # plan-isla-referencia phase 4: the Mediterranean of the reference, weathered (the flat saturated shades read as toys under the sun)
    "#A35F45": "Teja envejecida (terracota gastada al sol: tejados y lonas)",
    "#A8845E": "Madera curtida (pino viejo, gris calido)",
    "#6B5242": "Corteza vieja (troncos y postes oscuros, menos rojos)",
    "#C9BFA8": "Caliza sucia (la caliza con liquen y polvo)",
    # the art pass of 2026-12-22 (furniture): the tools' heads were a neutral grey that the sky's light turned blue in first person
    "#8C8173": "Acero mate (cabezas de herramientas: un gris acero calido que no azulea con la luz del cielo)",
    # the garden of the vega (economia-progresion-v3.md 7.2, 2026-12-22): the ripe tomato and the bean's pods have no shade of their own
    "#B5402B": "Rojo tomate (el tomate maduro del huerto)",
    "#9DB04E": "Verde haba (las vainas de las habas, mas claras que la mata)",
}

def mat(hexv, **kw):
    m = {"color": lin(hexv)}
    m.update(kw)
    m["_hex"] = hexv
    return m

MATERIALS = {
    "inc_sand":       mat("#EFE3C2", roughness=0.95),
    "inc_limestone":  mat("#C9BFA8", roughness=0.9, grain=0.8),
    "inc_lime":       mat("#F7F3E8", roughness=0.85),
    "inc_terracotta": mat("#A35F45", roughness=0.85, grain=0.35),
    "inc_clay":       mat("#A9714B", roughness=0.95),
    "inc_pine_bark":  mat("#6B5242", roughness=0.9, grain=0.5),
    "inc_wood":       mat("#A8845E", roughness=0.9, grain=0.45),
    "inc_pine_crown": mat("#3E6B3A", roughness=0.8, wind=0.15),
    "inc_olive":      mat("#7D8C4F", roughness=0.7, wind=0.15),
    "inc_cypress":    mat("#2F4F2C", roughness=0.85, wind=0.08),
    "inc_dry_grass":  mat("#BFA25A", roughness=0.9, wind=0.35, windHeight=1.0, doubleSided=True),
    "inc_wheat":      mat("#D9A83C", roughness=0.85, wind=0.3, windHeight=1.0, doubleSided=True),
    "inc_copper":     mat("#B87333", roughness=0.45, metallic=0.3),   # (more metallic reads dark brown without reflections to catch)
    "inc_verdigris":  mat("#4FA08A", roughness=0.7),
    "inc_bronze":     mat("#9C7A3C", roughness=0.45, metallic=0.3),
    "inc_iron":       mat("#4A4D52", roughness=0.5, metallic=0.3),
    "inc_iron_ore":   mat("#7A3B26", roughness=0.8, grain=0.5),
    "inc_tin":        mat("#B9BDC0", roughness=0.5, metallic=0.4),
    "inc_flint":      mat("#5E6E80", roughness=0.4),
    "inc_bougainvillea": mat("#C2187A", roughness=0.8),
    "inc_shutter":    mat("#2E5E8C", roughness=0.7),
    "inc_fire":       mat("#FF8A3C", roughness=1.0, emissive=[3.0, 1.1, 0.3]),
    "inc_ember":      mat("#FF5A26", roughness=1.0, emissive=[1.6, 0.35, 0.08]),
    "inc_turquoise":  mat("#2FA8A0", roughness=0.1),
    "inc_sea":        mat("#14608A", roughness=0.2),
    "inc_hollow":     mat("#2B2622", roughness=1.0),
    "inc_leather":    mat("#6B4A32", roughness=0.8),
    "inc_tilled":     mat("#6E4B32", roughness=1.0),
    "inc_skin":       mat("#C68E6A", roughness=0.7),
    "inc_stone_grey": mat("#9A9488", roughness=0.95, grain=0.7),
    "inc_earth":      mat("#9C7A58", roughness=1.0, grain=0.5),
    "inc_steel":      mat("#8C8173", roughness=0.6),
    "inc_tomato":     mat("#B5402B", roughness=0.45),
    "inc_bean_pod":   mat("#9DB04E", roughness=0.6),   # (not metallic: a metallic grey mirrors the sky and reads blue, as inc_iron did)
}
