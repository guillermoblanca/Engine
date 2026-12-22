# The automatons by trade (economy.json bots; economia-progresion-v3.md 5): their placeholder models and elements, one colour a trade. They were
# written into the JSON by hand (commit 139f910); here so that build.py keeps them (2026-12-22). The art lead makes the real ones later:
# edit them here, not in the JSON.
MODELS = {
    "inc_bot_porter": {
        "note": "the porter automaton (economia-progresion-v3.md 5): the wooden automaton with its trade's colour on the head, the band and the arms (blue: takes the logs). The art lead makes the real one later.",
        "parts": [
            {
                "name": "Body",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.35,
                    0
                ],
                "size": [
                    0.5,
                    0.6,
                    0.5
                ],
                "material": "inc_wood",
                "sides": 8
            },
            {
                "name": "Band",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.6,
                    0
                ],
                "size": [
                    0.54,
                    0.06,
                    0.54
                ],
                "material": "inc_shutter",
                "sides": 8
            },
            {
                "name": "Wheel",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.22,
                    0
                ],
                "rot": [
                    0,
                    0,
                    90
                ],
                "size": [
                    0.44,
                    0.1,
                    0.44
                ],
                "material": "inc_pine_bark",
                "sides": 10,
                "count": 2,
                "layout": "row",
                "spacing": 0.62
            },
            {
                "name": "Head",
                "shape": "box",
                "pos": [
                    0,
                    1.08,
                    0
                ],
                "size": [
                    0.38,
                    0.3,
                    0.34
                ],
                "material": "inc_shutter"
            },
            {
                "name": "Eye",
                "shape": "cylinder",
                "pos": [
                    0,
                    1.1,
                    0.16
                ],
                "rot": [
                    90,
                    0,
                    0
                ],
                "size": [
                    0.13,
                    0.05,
                    0.13
                ],
                "material": "inc_copper",
                "sides": 8
            },
            {
                "name": "Arm",
                "shape": "box",
                "pos": [
                    0,
                    0.72,
                    0.2
                ],
                "size": [
                    0.08,
                    0.08,
                    0.42
                ],
                "material": "inc_shutter",
                "count": 2,
                "layout": "row",
                "spacing": 0.64
            },
            {
                "name": "Key",
                "shape": "box",
                "pos": [
                    0,
                    0.85,
                    -0.32
                ],
                "size": [
                    0.04,
                    0.18,
                    0.14
                ],
                "material": "inc_copper"
            }
        ]
    },
    "inc_bot_mason": {
        "note": "the mason automaton (economia-progresion-v3.md 5): the wooden automaton with its trade's colour on the head, the band and the arms (white: strikes the quarry's rock). The art lead makes the real one later.",
        "parts": [
            {
                "name": "Body",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.35,
                    0
                ],
                "size": [
                    0.5,
                    0.6,
                    0.5
                ],
                "material": "inc_wood",
                "sides": 8
            },
            {
                "name": "Band",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.6,
                    0
                ],
                "size": [
                    0.54,
                    0.06,
                    0.54
                ],
                "material": "inc_lime",
                "sides": 8
            },
            {
                "name": "Wheel",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.22,
                    0
                ],
                "rot": [
                    0,
                    0,
                    90
                ],
                "size": [
                    0.44,
                    0.1,
                    0.44
                ],
                "material": "inc_pine_bark",
                "sides": 10,
                "count": 2,
                "layout": "row",
                "spacing": 0.62
            },
            {
                "name": "Head",
                "shape": "box",
                "pos": [
                    0,
                    1.08,
                    0
                ],
                "size": [
                    0.38,
                    0.3,
                    0.34
                ],
                "material": "inc_lime"
            },
            {
                "name": "Eye",
                "shape": "cylinder",
                "pos": [
                    0,
                    1.1,
                    0.16
                ],
                "rot": [
                    90,
                    0,
                    0
                ],
                "size": [
                    0.13,
                    0.05,
                    0.13
                ],
                "material": "inc_copper",
                "sides": 8
            },
            {
                "name": "Arm",
                "shape": "box",
                "pos": [
                    0,
                    0.72,
                    0.2
                ],
                "size": [
                    0.08,
                    0.08,
                    0.42
                ],
                "material": "inc_lime",
                "count": 2,
                "layout": "row",
                "spacing": 0.64
            },
            {
                "name": "Key",
                "shape": "box",
                "pos": [
                    0,
                    0.85,
                    -0.32
                ],
                "size": [
                    0.04,
                    0.18,
                    0.14
                ],
                "material": "inc_copper"
            }
        ]
    },
    "inc_bot_sawyer": {
        "note": "the sawyer automaton (economia-progresion-v3.md 5): the wooden automaton with its trade's colour on the head, the band and the arms (magenta: saws at the bench). The art lead makes the real one later.",
        "parts": [
            {
                "name": "Body",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.35,
                    0
                ],
                "size": [
                    0.5,
                    0.6,
                    0.5
                ],
                "material": "inc_wood",
                "sides": 8
            },
            {
                "name": "Band",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.6,
                    0
                ],
                "size": [
                    0.54,
                    0.06,
                    0.54
                ],
                "material": "inc_bougainvillea",
                "sides": 8
            },
            {
                "name": "Wheel",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.22,
                    0
                ],
                "rot": [
                    0,
                    0,
                    90
                ],
                "size": [
                    0.44,
                    0.1,
                    0.44
                ],
                "material": "inc_pine_bark",
                "sides": 10,
                "count": 2,
                "layout": "row",
                "spacing": 0.62
            },
            {
                "name": "Head",
                "shape": "box",
                "pos": [
                    0,
                    1.08,
                    0
                ],
                "size": [
                    0.38,
                    0.3,
                    0.34
                ],
                "material": "inc_bougainvillea"
            },
            {
                "name": "Eye",
                "shape": "cylinder",
                "pos": [
                    0,
                    1.1,
                    0.16
                ],
                "rot": [
                    90,
                    0,
                    0
                ],
                "size": [
                    0.13,
                    0.05,
                    0.13
                ],
                "material": "inc_copper",
                "sides": 8
            },
            {
                "name": "Arm",
                "shape": "box",
                "pos": [
                    0,
                    0.72,
                    0.2
                ],
                "size": [
                    0.08,
                    0.08,
                    0.42
                ],
                "material": "inc_bougainvillea",
                "count": 2,
                "layout": "row",
                "spacing": 0.64
            },
            {
                "name": "Key",
                "shape": "box",
                "pos": [
                    0,
                    0.85,
                    -0.32
                ],
                "size": [
                    0.04,
                    0.18,
                    0.14
                ],
                "material": "inc_copper"
            }
        ]
    },
    "inc_bot_feller": {
        "note": "the feller automaton (economia-progresion-v3.md 5): the wooden automaton with its trade's colour on the head, the band and the arms (green: fells the pines). The art lead makes the real one later.",
        "parts": [
            {
                "name": "Body",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.35,
                    0
                ],
                "size": [
                    0.5,
                    0.6,
                    0.5
                ],
                "material": "inc_wood",
                "sides": 8
            },
            {
                "name": "Band",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.6,
                    0
                ],
                "size": [
                    0.54,
                    0.06,
                    0.54
                ],
                "material": "inc_verdigris",
                "sides": 8
            },
            {
                "name": "Wheel",
                "shape": "cylinder",
                "pos": [
                    0,
                    0.22,
                    0
                ],
                "rot": [
                    0,
                    0,
                    90
                ],
                "size": [
                    0.44,
                    0.1,
                    0.44
                ],
                "material": "inc_pine_bark",
                "sides": 10,
                "count": 2,
                "layout": "row",
                "spacing": 0.62
            },
            {
                "name": "Head",
                "shape": "box",
                "pos": [
                    0,
                    1.08,
                    0
                ],
                "size": [
                    0.38,
                    0.3,
                    0.34
                ],
                "material": "inc_verdigris"
            },
            {
                "name": "Eye",
                "shape": "cylinder",
                "pos": [
                    0,
                    1.1,
                    0.16
                ],
                "rot": [
                    90,
                    0,
                    0
                ],
                "size": [
                    0.13,
                    0.05,
                    0.13
                ],
                "material": "inc_copper",
                "sides": 8
            },
            {
                "name": "Arm",
                "shape": "box",
                "pos": [
                    0,
                    0.72,
                    0.2
                ],
                "size": [
                    0.08,
                    0.08,
                    0.42
                ],
                "material": "inc_verdigris",
                "count": 2,
                "layout": "row",
                "spacing": 0.64
            },
            {
                "name": "Key",
                "shape": "box",
                "pos": [
                    0,
                    0.85,
                    -0.32
                ],
                "size": [
                    0.04,
                    0.18,
                    0.14
                ],
                "material": "inc_copper"
            }
        ]
    }
}

ELEMENTS = {
    "bot_porter": {
        "kind": "prop",
        "footprint": [
            0.7,
            0.7
        ],
        "height": 1.2,
        "note": "the porter automaton (economy.json bots): drawn where the game moves it, blue: takes the logs",
        "parts": [
            {
                "model": "inc_bot_porter"
            }
        ]
    },
    "bot_mason": {
        "kind": "prop",
        "footprint": [
            0.7,
            0.7
        ],
        "height": 1.2,
        "note": "the mason automaton (economy.json bots): drawn where the game moves it, white: strikes the quarry's rock",
        "parts": [
            {
                "model": "inc_bot_mason"
            }
        ]
    },
    "bot_sawyer": {
        "kind": "prop",
        "footprint": [
            0.7,
            0.7
        ],
        "height": 1.2,
        "note": "the sawyer automaton (economy.json bots): drawn where the game moves it, magenta: saws at the bench",
        "parts": [
            {
                "model": "inc_bot_sawyer"
            }
        ]
    },
    "bot_feller": {
        "kind": "prop",
        "footprint": [
            0.7,
            0.7
        ],
        "height": 1.2,
        "note": "the feller automaton (economy.json bots): drawn where the game moves it, green: fells the pines",
        "parts": [
            {
                "model": "inc_bot_feller"
            }
        ]
    }
}
