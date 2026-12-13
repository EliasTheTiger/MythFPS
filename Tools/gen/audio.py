"""Renders all of MythFPS's sound from code (no recorded or third-party samples).
Outputs Art/Audio/<Folder>/S_<Cue>[_NN].wav and Art/Audio/manifest.json, which
Tools/SetupArt.py reads to import each file into /Game/Myth/Audio/<Folder> with its
sound class and looping flag.

  pip install numpy scipy
  python Tools/gen/audio.py            # everything
  python Tools/gen/audio.py Voice      # one folder
"""
import json, os, sys, time
import numpy as np
from scipy import signal

sys.path.insert(0, os.path.dirname(__file__))
from audio_dsp import write_wav, SR  # noqa: E402
import audio_sfx as fx  # noqa: E402
import audio_voice as vo  # noqa: E402
import audio_music as mu  # noqa: E402
import audio_weather as we  # noqa: E402

OUT = os.path.normpath(os.path.join(os.path.dirname(__file__), "..", "..", "Art", "Audio"))

# folder -> sound class asset in /Game/Myth/Audio
CLASSES = {"SFX": "SC_Effects", "UI": "SC_Effects", "Voice": "SC_Voice", "Ambience": "SC_Ambience", "Music": "SC_Music"}
RATES = {"Ambience": 32000, "Music": 44100}

# (folder, cue, generator(seed) -> audio, variants, loop)
CUES = [
    # weapons
    ("SFX", "SlingFire", fx.sling_fire, 4, False),
    ("SFX", "SlingRicochet", fx.sling_ricochet, 2, False),
    ("SFX", "BoltFire", fx.bolt_fire, 3, False),
    ("SFX", "BoltAlt", fx.bolt_alt, 2, False),
    ("SFX", "ReloadSling", fx.reload_sling, 1, False),
    ("SFX", "ReloadBolt", fx.reload_bolt, 1, False),
    ("SFX", "WeaponEquip", fx.weapon_equip, 2, False),
    # impacts
    ("SFX", "ImpactStone", fx.impact_stone, 4, False),
    ("SFX", "ImpactFlesh", fx.impact_flesh, 4, False),
    ("SFX", "ImpactWeak", fx.impact_weak, 2, False),
    ("SFX", "ImpactBolt", fx.impact_bolt, 3, False),
    ("SFX", "Explosion", fx.explosion, 2, False),
    # movement
    ("SFX", "StepStone", fx.step_stone, 6, False),
    ("SFX", "StepGrass", fx.step_grass, 6, False),
    ("SFX", "Jump", fx.jump, 2, False),
    ("SFX", "Land", fx.land, 3, False),
    ("SFX", "Dash", fx.dash, 2, False),
    ("SFX", "Slide", fx.slide, 1, False),
    # world
    ("SFX", "BreakStone", fx.break_stone, 2, False),
    ("SFX", "BreakPottery", fx.break_pottery, 3, False),
    ("SFX", "BreakWood", fx.break_wood, 2, False),
    ("SFX", "FireIgnite", fx.fire_ignite, 2, False),
    ("SFX", "FireLoop", fx.fire_loop, 1, True),
    ("SFX", "ForgeHeat", fx.forge_heat, 2, False),
    ("SFX", "ThunderNear", lambda s: fx.thunder(s, True), 3, False),
    ("SFX", "ThunderFar", lambda s: fx.thunder(s + 20, False), 3, False),
    ("SFX", "Splash", we.splash, 3, False),
    ("SFX", "ShieldBreak", fx.shield_break, 1, False),
    ("SFX", "OrbCast", fx.orb_cast, 2, False),
    ("SFX", "WispCast", fx.wisp_cast, 2, False),
    ("SFX", "OrbImpact", fx.orb_impact, 2, False),
    ("SFX", "BossSlam", fx.boss_slam, 2, False),
    ("SFX", "Shockwave", fx.shockwave, 1, False),
    ("SFX", "GeyserWarn", fx.geyser_warn, 1, False),
    ("SFX", "GeyserErupt", fx.geyser_erupt, 2, False),
    ("SFX", "Summon", fx.summon, 1, False),
    ("SFX", "Altar", fx.altar, 1, False),
    ("SFX", "Pickup", fx.pickup, 2, False),
    ("SFX", "Lore", fx.lore, 1, False),
    # third weapon and close combat
    ("SFX", "BlunderbussFire", fx.blunderbuss_fire, 3, False),
    ("SFX", "ReloadBlunderbuss", fx.reload_blunderbuss, 1, False),
    ("SFX", "MeleeHit", fx.melee_hit, 3, False),
    ("SFX", "MeleeWhiff", fx.melee_whiff, 3, False),
    ("SFX", "Finisher", fx.finisher, 2, False),
    ("SFX", "PerfectDodge", fx.perfect_dodge, 1, False),
    ("SFX", "PoiseBreak", fx.poise_break, 2, False),
    ("UI", "StreakUp", fx.streak_up, 1, False),
    # UI (2D)
    ("UI", "UIClick", fx.ui_click, 1, False),
    ("UI", "UIHover", fx.ui_hover, 1, False),
    ("UI", "UIBack", fx.ui_back, 1, False),
    ("UI", "HitMarker", fx.hitmarker, 1, False),
    ("UI", "KillMarker", fx.killmarker, 1, False),
    ("UI", "LevelUp", fx.level_up, 1, False),
    # heroine
    ("Voice", "HeroHurt", vo.hero_hurt, 4, False),
    ("Voice", "HeroDeath", vo.hero_death, 1, False),
    ("Voice", "HeroEffort", vo.hero_effort, 3, False),
    # stingers and music
    ("Music", "Discovery", fx.discovery, 1, False),
    ("Music", "Theme", lambda s: mu.music_theme(), 1, True),
    ("Music", "Combat", lambda s: mu.music_combat(), 1, True),
    ("Music", "Boss", lambda s: mu.music_boss(), 1, True),
    # ambience
    ("Ambience", "AmbSanctuary", lambda s: mu.ambience_sanctuary(), 1, True),
    ("Ambience", "AmbNecropolis", lambda s: mu.ambience_necropolis(), 1, True),
    ("Ambience", "AmbGrove", lambda s: mu.ambience_grove(), 1, True),
    ("Ambience", "AmbStorm", lambda s: mu.ambience_storm(), 1, True),
    ("Ambience", "AmbRain", lambda s: we.rain_loop(), 1, True),
]

VOICE_COUNTS = {"Alert": 2, "Attack": 2, "Pain": 3, "Death": 2}
for creature, gen in vo.SETS.items():
    for kind, count in VOICE_COUNTS.items():
        if creature == "Ushumgal" and kind == "Death":
            count = 1
        CUES.append(("Voice", creature + kind, (lambda g, k: (lambda s: g(k, s)))(gen, kind), count, False))


def resample(x, rate):
    if rate == SR:
        return x
    from math import gcd
    g = gcd(SR, rate)
    return signal.resample_poly(x, rate // g, SR // g, axis=-1)


def main(only=None):
    manifest = []
    t_start = time.time()
    for folder, cue, gen, variants, loop in CUES:
        if only and folder not in only and cue not in only:
            continue
        rate = RATES.get(folder, SR)
        for v in range(variants):
            name = "S_%s" % cue if variants == 1 else "S_%s_%02d" % (cue, v + 1)
            data = np.asarray(gen(v * 17 + 3), dtype=np.float64)
            data = resample(data, rate)
            peak = np.max(np.abs(data))
            if peak > 0.999:
                data = data / peak * 0.999
            path = os.path.join(OUT, folder, name + ".wav")
            write_wav(path, data, rate)
            dur = data.shape[-1] / rate
            manifest.append({"name": name, "folder": folder, "cue": cue, "class": CLASSES[folder], "loop": loop,
                             "channels": 1 if data.ndim == 1 else data.shape[0], "seconds": round(dur, 3)})
            print("%-28s %6.2fs  %s" % (folder + "/" + name, dur, "loop" if loop else ""))
    if not only:
        with open(os.path.join(OUT, "manifest.json"), "w") as fh:
            json.dump(manifest, fh, indent=1, ensure_ascii=False)
    print("rendered %d files in %.1fs" % (len(manifest), time.time() - t_start))


if __name__ == "__main__":
    main(set(sys.argv[1:]) or None)
