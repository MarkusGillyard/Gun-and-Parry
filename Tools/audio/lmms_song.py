"""Writes LMMS 1.2 projects from Python and renders them. Copyright 2026-2027 Cinqic. All rights reserved.

Used by make_music.py. A Song holds tracks (one SoundFont program each) and mixer channels; save()
writes a .mmp that opens in LMMS like any other project, render() plays it to a WAV without a window.
Facts about LMMS 1.2.2 this relies on, all measured:
  - its keys are an octave below MIDI (key 57 sounds A4, MIDI 69);
  - a note at volume 100 plays at MIDI velocity 127 when the track's base velocity is 127;
  - 48 ticks to a quarter note; a model with automation is saved as an element with an id;
  - a render ends a bar after the last note and skips muted tracks, so a silent note (track volume 0)
    marks where the last echo has died away.
"""
import os
import subprocess
from xml.sax.saxutils import quoteattr

TICKS = 48
LIBS = "/media/cinqic/Cinqic Storage/GunParry/audio-libs"
LMMS = os.path.expanduser("~/Applications/lmms/lmms-1.2.2-linux-x86_64.AppImage")


def eq(low_cut=None, high_cut=None, low_shelf=None, high_shelf=None, peaks=()):
    """An LMMS equaliser. Shelves and peaks are (Hz, dB) and (Hz, dB, octaves)."""
    a = {"Inputgain": 0, "Outputgain": 0, "AnalyseIn": 0, "AnalyseOut": 0}
    if low_cut:
        a.update(HPactive=1, HPfreq=low_cut, HPres=0.707, HP12=1, HP=0)
    if high_cut:
        a.update(LPactive=1, LPfreq=high_cut, LPres=0.707, LP12=1, LP=0)
    if low_shelf:
        a.update(Lowshelfactive=1, LowShelffreq=low_shelf[0], Lowshelfgain=low_shelf[1], LowShelfres=0.8)
    if high_shelf:
        a.update(Highshelfactive=1, Highshelffreq=high_shelf[0], HighShelfgain=high_shelf[1], HighShelfres=0.8)
    for n, (hz, db, width) in enumerate(peaks, 1):
        a.update({f"Peak{n}active": 1, f"Peak{n}freq": hz, f"Peak{n}gain": db, f"Peak{n}bw": width})
    return "eq", "<Eq " + " ".join(f'{k}="{v}"' for k, v in a.items()) + "/>"


def hall(size, color):
    return "reverbsc", f'<ReverbSCControls input_gain="0" size="{size}" color="{color}" output_gain="0"/>'


class Track:
    def __init__(self, layer, name, font, program, volume, pan, channel):
        self.layer, self.name, self.font, self.program = layer, name, font, program
        self.volume, self.pan, self.channel = volume, pan, channel
        self.clips = []   # (first tick, name, [(tick in clip, ticks, midi key, velocity)])
        self.swell = []   # (tick, share of the volume) or nothing


class Song:
    def __init__(self, bpm, beats, bars, tail_bars, notes):
        self.bpm, self.beats, self.bars, self.tail_bars, self.notes = bpm, beats, bars, tail_bars, notes
        self.tracks, self.channels = [], []  # channel: (name, volume, [effects], {target number: amount})

    def xml(self, only=None):
        """The project; with only (a track) everything else is left out, which renders much faster."""
        bar = TICKS * self.beats
        out = ['<?xml version="1.0"?>', "<!DOCTYPE lmms-project>",
               '<lmms-project version="1.0" type="song" creator="LMMS" creatorversion="1.2.2">',
               f'<head timesig_numerator="{self.beats}" timesig_denominator="4" bpm="{self.bpm}" mastervol="100" masterpitch="0"/>',
               '<song><trackcontainer type="song" width="1200" height="700" x="5" y="5" visible="1" minimized="0" maximized="0">']
        curves = []
        for number, t in enumerate(self.tracks):
            if only is not None and t is not only:
                continue
            # Beyond LMMS's 200 % the player's own gain makes up the rest.
            boost = 2 if t.volume > 100 else 1
            volume = f' vol="{t.volume / boost:.2f}"'
            inner = ""
            if t.swell:
                volume, inner = "", f'<vol id="{9000 + number}" value="{t.volume / boost:.2f}" scale_type="linear"/>'
                curves.append((t, 9000 + number, t.volume / boost))
            out.append(f'<track type="0" name={quoteattr(t.layer + ": " + t.name)} muted="0" solo="0">'
                       f'<instrumenttrack{volume} pan="{t.pan}" pitch="0" pitchrange="1" basenote="57" fxch="{t.channel}" usemasterpitch="1">{inner}'
                       '<midiport inputcontroller="0" fixedoutputvelocity="-1" outputcontroller="0" basevelocity="127" outputprogram="1" writable="0" '
                       'fixedinputvelocity="-1" inputchannel="0" fixedoutputnote="-1" outputchannel="1" readable="0"/>'
                       f'<instrument name="sf2player"><sf2player src={quoteattr(os.path.join(LIBS, "GunParry-" + t.font + ".sf2"))} bank="0" '
                       f'patch="{t.program}" gain="{boost}" reverbOn="0" chorusOn="0"/></instrument></instrumenttrack>')
            for start, name, notes in t.clips:
                out.append(f'<pattern type="1" name={quoteattr(name)} pos="{start}" muted="0" steps="16" len="{bar}">')
                out += [f'<note pos="{at}" len="{long}" key="{key - 12}" vol="{max(1, round(velocity / 1.27))}" pan="0"/>' for at, long, key, velocity in sorted(notes)]
                out.append("</pattern>")
            out.append("</track>")
        for t, ident, full in curves:
            last = max(at for at, _ in t.swell)
            out.append(f'<track type="5" name={quoteattr("Swell, " + t.layer + ": " + t.name)} muted="0" solo="0"><automationtrack/>'
                       f'<automationpattern name={quoteattr("Swell " + t.name)} pos="0" len="{last}" mute="0" prog="1" tens="1">')
            out += [f'<time pos="{at}" value="{full * share:.2f}"/>' for at, share in t.swell]
            out.append(f'<object id="{ident}"/></automationpattern></track>')
        end = (1 + self.bars + self.tail_bars - 1) * bar
        out.append('<track type="0" name="End (silent: leaves room for the last echo)" muted="0" solo="0"><instrumenttrack vol="0" pan="0" fxch="0">'
                   '<instrument name="tripleoscillator"/></instrumenttrack>'
                   f'<pattern type="1" name="End" pos="{end}" muted="0" steps="16" len="{bar}"><note pos="0" len="12" key="57" vol="1" pan="0"/></pattern></track>')
        out.append('</trackcontainer><fxmixer width="700" height="330" x="5" y="710" visible="1" minimized="0" maximized="0">'
                   '<fxchannel num="0" name="Master" volume="1" muted="0" soloed="0"><fxchain numofeffects="0" enabled="0"/></fxchannel>')
        for number, (name, volume, effects, sends) in enumerate(self.channels, 1):
            out.append(f'<fxchannel num="{number}" name={quoteattr(name)} volume="{volume}" muted="0" soloed="0"><fxchain numofeffects="{len(effects)}" enabled="{int(bool(effects))}">')
            out += [f'<effect name="{kind}" on="1" wet="1" gate="0" autoquit="8000" syncmode="0">{controls}<key/></effect>' for kind, controls in effects]
            out.append("</fxchain>" + "".join(f'<send channel="{to}" amount="{amount}"/>' for to, amount in sends.items()) + "</fxchannel>")
        out.append("</fxmixer>")
        out.append('<projectnotes width="560" height="400" x="640" y="330" visible="1" minimized="0" maximized="0"><![CDATA[' + self.notes + "]]></projectnotes>")
        out.append(f'<timeline lp0pos="{bar}" lp1pos="{bar * (1 + self.bars)}" lpstate="1"/></song></lmms-project>')
        return "\n".join(out) + "\n"

    def save(self, path, only=None):
        with open(path + ".part", "w", encoding="utf-8") as handle:
            handle.write(self.xml(only))
        os.replace(path + ".part", path)


def unpack(work):
    """LMMS itself, unpacked once into the work folder: an AppImage cannot always mount itself."""
    run = os.path.join(work, "squashfs-root", "AppRun")
    if not os.path.exists(run):
        subprocess.run([LMMS, "--appimage-extract"], cwd=work, check=True, stdout=subprocess.DEVNULL)
    return run


def render(run, project, wav, work, slot=0):
    """Plays a project to a 32-bit float WAV, with settings of its own: the user's are never touched."""
    settings = wav + ".lmmsrc.xml"
    with open(settings, "w", encoding="utf-8") as handle:
        handle.write('<?xml version="1.0"?>\n<!DOCTYPE lmms-config-file>\n<lmms version="1.2.2" configversion="1">\n'
                     f' <paths workingdir="{os.path.join(work, "lmms-home")}/"/>\n <app configured="1" disableautoquit="1" nanhandler="1" nommpz="1"/>\n</lmms>\n')
    # Two cores each: LMMS would start a thread per core and have most of them wait.
    cores = f"{2 * (slot % 8)}-{2 * (slot % 8) + 1}" if (os.cpu_count() or 1) >= 16 else f"0-{(os.cpu_count() or 1) - 1}"
    done = subprocess.run(["taskset", "-c", cores, run, "-c", settings, "render", project, "-o", wav, "-f", "wav", "-a", "-x", "1"], cwd=work,
                          env=dict(os.environ, QT_QPA_PLATFORM="offscreen"), capture_output=True, text=True, timeout=600)
    if done.returncode or not os.path.exists(wav):
        raise SystemExit(f"LMMS could not render {project}:\n{done.stdout[-1500:]}{done.stderr[-1500:]}")
