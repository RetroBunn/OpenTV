"""The add-on on NVDA's own modules, rather than on stand-ins of them.

Only what talks to Windows or to the rest of NVDA is stood in for: the log, the config,
the audio player.  The synth base class, its settings, the speech commands, the language
handling, and the part of speech.speak that decides which language things are sent in
are NVDA's, out of its source.  Automatic language switching is what it is most about.

Usage: python tests/nvda_source_test.py build/bin/opentv-<version>.nvda-addon nvda-release-2025.1

The second is where NVDA's source has been unpacked.
"""

import importlib
import os
import re
import sys
import tempfile
import textwrap
import types
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NVDA = os.path.join(os.path.abspath(sys.argv[2]), 'source')
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, 'tests'))
import nvda_binding_test as T      # noqa: E402  the player, and nothing else of it

addon = tempfile.mkdtemp('-opentv')
zipfile.ZipFile(sys.argv[1]).extractall(addon)
sys.path.insert(0, NVDA)


def module(name, **kw):
    m = types.ModuleType(name)
    m.__dict__.update(kw)
    sys.modules[name] = m
    return m


class Log:
    def __getattr__(self, name):
        def f(*a, **k):
            if name in ('error', 'warning', 'exception'):
                print('   log.%s:' % name, *a)
        return f


class Conf(dict):
    class _Profiles(list):
        pass
    profiles = [{}]
    spec = {}

    def isSet(self, *a):
        return False


# The output device is in speech before NVDA 2025.1, and in audio from it.
speechConf = Conf(autoLanguageSwitching=True, autoDialectSwitching=False, trustVoiceLanguage=True, synth='opentv',
                  opentv=Conf(capPitchChange=30), outputDevice='default')
import builtins                    # noqa: E402
builtins._ = lambda x: x
builtins.pgettext = lambda c, x: x
module('logHandler', log=Log())
module('config', conf=Conf(audio={'outputDevice': 'default'}, speech=speechConf), isAppX=False, pre_configSave=types.SimpleNamespace(register=lambda f: None, unregister=lambda f: None))
module('winVersion', getWinVer=lambda: 10, WIN10=10)
module('globalVars', appArgs=types.SimpleNamespace(
    language='en', secure=False, configPath=tempfile.mkdtemp('-opentv-config')), appDir=NVDA, settingsRing=None)
module('synthSettingsRing', SynthSettingsRing=type('SynthSettingsRing', (), {
    '__init__': lambda self, synth: None, 'updateSupportedSettings': lambda self, synth: None}))
module('speechDictHandler', loadVoiceDict=lambda synth: None)
module('garbageHandler', TrackedObject=object, notifyObjectDeletion=lambda o: None)
module('winKernel')
module('nvwave', WavePlayer=T.FakePlayer)
for name in ('speech', 'synthDrivers', 'autoSettingsUtils'):
    m = module(name)
    m.__path__ = [os.path.join(NVDA, name)]
sys.modules['synthDrivers'].__path__.insert(0, os.path.join(addon, 'synthDrivers'))

import synthDriverHandler as H     # noqa: E402
import speech.commands as commands  # noqa: E402
import languageHandler             # noqa: E402
opentv = importlib.import_module('synthDrivers.opentv')
_opentv = importlib.import_module('synthDrivers._opentv')
assert opentv.__file__.startswith(addon), opentv.__file__
for m in ('synthDriverHandler', 'driverHandler', 'speech.commands', 'languageHandler', 'baseObject',
          'autoSettingsUtils.driverSetting'):
    assert sys.modules[m].__file__.startswith(NVDA), m
assert issubclass(opentv.SynthDriver, H.SynthDriver)
synth = opentv.SynthDriver()
H._curSynth = synth
print('the driver is constructed on NVDA %s' % '.'.join(re.findall(
    r'^version_(?:year|major) = (\d+)', open(os.path.join(NVDA, 'buildVersion.py'), encoding='utf-8').read(), re.M)),
      '(%d-bit)' % (T.struct.calcsize('P') * 8))
bad = 0


def check(ok, what):
    global bad
    print('%-70s %s' % (what, 'ok' if ok else 'FAIL'))
    bad += not ok


check(synth.language == 'en_US', "NVDA's own idea of the voice's language is %r" % synth.language)
check(synth.availableLanguages == {'en_US', 'de_DE', 'fr_FR', 'es_MX', 'it_IT', 'en_GB', 'zh_CN'}, 'and of those there are')
check(all(languageHandler.normalizeLanguage(x) == opentv._normalizeLanguage(x)
          for x in ('en', 'en-gb', 'EN_us', 'de_AT', 'pt-br', 'zh_CN')), 'languages are written as NVDA writes them')
check(all(languageHandler.getLanguageDescription(x) for x in synth.availableLanguages)
      if hasattr(languageHandler, 'getLanguageDescription') else True, 'and Windows has a name for each')

# The part of speech.speak that fills in the languages, as it stands in the source.
src = open(os.path.join(NVDA, 'speech', 'speech.py'), encoding='utf-8').read()
a = src.index('	autoLanguageSwitching = config.conf["speech"]["autoLanguageSwitching"]\n	autoDialectSwitching')
b = src.index('	if not speechSequence:\n', a)
code = compile(textwrap.dedent(src[a:b]), 'speech.speak', 'exec')
g = re.search(r'^def getCurrentLanguage.*?(?=^def )', src, re.S | re.M).group(0)
env = {'config': sys.modules['config'], 'getSynth': H.getSynth, 'languageHandler': languageHandler,
       'LangChangeCommand': commands.LangChangeCommand, 'SuppressUnicodeNormalizationCommand': type('S', (), {})}
exec(g, env)
speechConf['unicodeNormalization'] = False


def through(seq):
    """What NVDA sends the driver of a sequence."""
    loc = dict(env, speechSequence=seq)
    exec(code, loc)
    return loc['speechSequence']


sent = []
real = _opentv.speakPieces
_opentv.speakPieces = lambda pieces, home=None: sent.append((pieces, home))
ids = {v: k for k, v in synth._voiceIds.items()}


def say(seq):
    sent.clear()
    synth.speak(through(seq))
    pieces, home = sent[0]
    return [(ids[p.settings[0]], p.text) for p in pieces]


L, I, P = commands.LangChangeCommand, commands.IndexCommand, commands.PitchCommand
check(say(['Hello.']) == [('en:0', 'Hello.')], 'text of no language is in the chosen voice')
check(say([L('de'), 'Guten Tag.', L(None), 'Hello.']) == [('de:0', 'Guten Tag.'), ('en:0', 'Hello.')],
      'a German paragraph is German, and what is after it is not')
check(say([L('en_GB'), 'Colour.']) == [('en:0', 'Colour.')], 'British, with dialects off, is the chosen voice')
speechConf['autoDialectSwitching'] = True
check(say([L('en_GB'), 'Colour.', L('en_US'), 'Color.']) == [('en-GB:0', 'Colour.'), ('en:0', 'Color.')],
      'and with them on is British')
speechConf['autoDialectSwitching'] = False
check(say([L('ja'), 'x']) == [('en:0', 'x')], 'a language there is no voice for is in the chosen voice')
synth.voice = 'es:10'
check(synth.language == 'es_MX' and say([L('es_ES'), 'Hola.', L('fr'), 'Bonjour.']) ==
      [('es:10', 'Hola.'), ('fr:10', 'Bonjour.')], 'Francisco is Fabrice in French, and is kept for Spain')
speechConf['trustVoiceLanguage'] = False
languageHandler.getLanguage = lambda: 'en'
check(say(['Desktop', L('es'), 'Hola.']) == [('en:10', 'Desktop'), ('es:10', 'Hola.')],
      "and without trust in the voice's language, NVDA's own is English")
speechConf['trustVoiceLanguage'] = True
synth.voice = 'en:0'
speechConf['autoLanguageSwitching'] = False
check(say([L('de'), 'Guten Tag.']) == [('en:0', 'Guten Tag.')], 'with switching off there is none')
speechConf['autoLanguageSwitching'] = True

# a voice that somebody has made, in NVDA's own keeping of the list
store = importlib.import_module('synthDrivers._opentvVoices')
before = list(synth.availableVoices)
mine = store.save(None, 'Mine', 'de:4', dict(store.defaults('de:4'), pitch=130, head=90))
check(list(synth.availableVoices) == before, 'NVDA keeps the list of voices it was first given')
synth.refreshVoices()
check(list(synth.availableVoices) == before + [mine], 'and has another once it is told to')
H.changeVoice(synth, mine)
check(synth.voice == mine and synth.language == 'de_DE', 'a custom voice is chosen as any other')
sent.clear()
synth.speak(through([L('de'), 'Guten Tag.', L('fr'), 'Bonjour.']))
check([p.settings[0].like for p in sent[0][0]] == [synth._voiceIds['de:4'], synth._voiceIds['fr:4']],
      'and is the same speaker in another language')
store.delete(mine)
synth.refreshVoices()
check(synth.voice == 'de:4' and list(synth.availableVoices) == before, 'and is gone when it is deleted')
synth.voice = 'en:0'

# a capital, with the pitch NVDA's own command works out
sent.clear()
synth.speak(through([L('fr'), P(multiplier=1.3), 'A', P(), I(5)]))
pieces, home = sent[0]
print('   a capital in French:', [(ids[p.settings[0]], p.text.replace('\x1b', 'ESC'), p.marks) for p in pieces])
check(len(pieces) == 1 and pieces[0].text.endswith('A') and pieces[0].marks == (5,), 'a capital in French is raised')

# and it sounds
_opentv.speakPieces = real
reached = []
# Held here, since NVDA keeps only weak references to them.
handlers = [lambda synth=None, index=None: reached.append(index), lambda synth=None: reached.append(None)]
H.synthIndexReached.register(handlers[0])
H.synthDoneSpeaking.register(handlers[1])
before = len(_opentv.player.data)
synth.speak(through([I(1), 'Hello there.', I(2), L('de'), 'Guten Tag.', I(3), L('it'), 'Buongiorno.', I(4)]))
_opentv.bgQueue.join()
check(reached == [1, 2, 3, 4, None], 'three languages in one utterance, with their marks in order and one end')
check(len(_opentv.player.data) > before + 60000, 'and there is audio for all of it')
synth.terminate()
print('all passed' if not bad else 'FAILED')
sys.exit(bool(bad))
