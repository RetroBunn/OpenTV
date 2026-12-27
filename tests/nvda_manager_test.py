"""The voice manager's dialogs, with wx and with NVDA's own helpers for making dialogs.

They are made and worked, and never shown: showing one would take the focus from
whatever is being done on the computer.  What NVDA would be told of them is asked of the
controls: their labels, their order and their values.

Usage: python tests/nvda_manager_test.py nvda-release-2025.1 [picture.png]

The first is where NVDA's source has been unpacked.  It wants a Python that has wx.  With
a second, the editor is drawn off the screen, without the focus, and saved as a picture.
"""

import importlib
import os
import re
import struct
import sys
import tempfile
import types

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NVDA = os.path.join(os.path.abspath(sys.argv[1]), "source")
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(ROOT, "tests"))
import nvda_binding_test as T      # noqa: E402

import wx                          # noqa: E402

check = T.check
T.install_stubs()
T.install_driver_stubs()


def module(name, **kw):
	m = types.ModuleType(name)
	m.__dict__.update(kw)
	sys.modules[name] = m
	return m


app = wx.App(False)
frame = wx.Frame(None)
frame.sysTrayIcon = wx.Frame(frame)
frame.sysTrayIcon.toolsMenu = wx.Menu()
popups = []
frame.prePopup = lambda: popups.append("pre")
frame.postPopup = lambda: popups.append("post")

#: What the message boxes said, and what is answered to the next ones.
messages, answers = [], []


def messageBox(message, caption="", style=wx.OK, parent=None):
	messages.append(message)
	return answers.pop(0) if answers else wx.OK


gui = module("gui", mainFrame=frame, messageBox=messageBox)
gui.__path__ = [os.path.join(NVDA, "gui")]
importlib.import_module("gui.guiHelper")
# The one control wanted out of a module that wants most of NVDA.
source = open(os.path.join(NVDA, "gui", "nvdaControls.py"), encoding="utf-8").read()
controls = module("gui.nvdaControls", wx=wx)
exec(re.search(r"^class SelectOnFocusSpinCtrl.*?(?=^\S)", source, re.S | re.M).group(0), controls.__dict__)
gui.nvdaControls = controls


class GlobalPluginBase:
	def terminate(self):
		pass


module("globalPluginHandler", GlobalPlugin=GlobalPluginBase)
cancelled = []
sys.modules["speech"].cancelSpeech = lambda: cancelled.append(True)

current = None


def changeVoice(synth, voice):
	synth.voice = voice


handler = sys.modules["synthDriverHandler"]
handler.getSynth = lambda: current
handler.changeVoice = changeVoice

sys.path.insert(0, T.ADDON)
from synthDrivers import _opentv, _opentvVoices as store   # noqa: E402

_opentv._dllPath = lambda: os.path.join(
	ROOT, "build", "bin", {8: "tvtts64.dll", 4: "tvtts.dll"}[struct.calcsize("P")])
manager = importlib.import_module("globalPlugins.opentvVoiceManager")

import globalVars                  # noqa: E402

# ---- the menu

globalVars.appArgs.secure = True
plugin = manager.GlobalPlugin()
check(frame.sysTrayIcon.toolsMenu.GetMenuItemCount() == 0, "it is not in the menu at the sign-in screen")
plugin.terminate()
globalVars.appArgs.secure = False
plugin = manager.GlobalPlugin()
items = list(frame.sysTrayIcon.toolsMenu.GetMenuItems())
check([i.GetItemLabelText() for i in items] == ["OpenTV Voice Manager..."], "it is in the Tools menu")
shown = []
realShow = manager.VoiceManagerDialog.Show
manager.VoiceManagerDialog.Show = lambda self, show=True: shown.append(self)
plugin._onManager(None)
check(len(shown) == 1 and popups == ["pre", "post"], "which opens it, as NVDA opens its own")
shown[0].Raise = lambda: shown.append("raised")
plugin._onManager(None)
check(shown[1:] == ["raised"], "once")
shown[0].Destroy()
manager.VoiceManagerDialog.Show = realShow

# ---- the list, with another synthesizer in use


def children(window):
	"""Every control in a window, in the order that Tab goes and NVDA reads."""
	for w in window.GetChildren():
		yield w
		yield from children(w)


def labelled(window):
	"""The controls, by the label each comes after."""
	out, last = {}, None
	for w in children(window):
		if isinstance(w, wx.StaticText):
			last = w.GetLabel()
		elif isinstance(w, (wx.TextCtrl, wx.Choice, wx.SpinCtrl, wx.ListBox)):
			out[last] = w
			last = None
	return out


dialog = manager.VoiceManagerDialog(frame)
check(list(labelled(dialog)) == ["Custom &voices:"], "the list has a label")
check([b.GetLabel() for b in children(dialog) if isinstance(b, wx.Button)][:5] ==
	["&New...", "&Edit...", "&Delete", "E&xport...", "&Import..."], "and there are the buttons")
check(dialog.newButton.IsEnabled() and dialog.importButton.IsEnabled() and not any(
	b.IsEnabled() for b in (dialog.editButton, dialog.deleteButton, dialog.exportButton)),
	"with nothing in the list there is nothing to edit, delete or export")

#: What is done to the next editor in place of showing it, which returns how it closed.
script = None
editors = []


def showModal(self):
	editors.append(self)
	self.EndModal = lambda code: setattr(self, "ended", code)
	self.ended = wx.ID_CANCEL
	script(self)
	return self.ended


manager.VoiceEditorDialog.ShowModal = showModal
params = {p.key: p for p in _opentv.params()}


def looked(d):
	found = labelled(d)
	spins = {k: w for k, w in found.items() if isinstance(w, wx.SpinCtrl)}
	check(d.GetTitle() == "New voice" and list(found)[:2] == ["&Name:", "&Base voice:"],
		"a new voice has a name and a voice it is made from")
	check(len(d.baseChoice.GetStrings()) == _opentv.voiceCount()
		and d.baseChoice.GetStringSelection() == "Peter (American English)", "which is any of them")
	check(len(spins) == len(params) and list(spins)[0] == "Pitch (50 to 500 Hz):",
		"and a labelled box for everything there is to set")
	check(all((w.GetMin(), w.GetMax()) == (p.min, p.max) for w, p in zip(spins.values(), params.values())),
		"with its range")
	check(d._values() == store.defaults("en:0"), "set as that voice is")
	groups = {w.GetLabel(): w for w in children(d) if isinstance(w, wx.StaticBox)}
	check(list(groups) == list(dict.fromkeys(p.group for p in params.values())), "in groups")
	check(all(d.spins[k].GetParent() is groups[p.group] for k, p in params.items()),
		"that each box is inside, so that NVDA says which")
	places = [w.GetScreenRect() for w in spins.values()]
	check(all(a.Bottom < b.Top for a, b in zip(places, places[1:])) and all(p.Width > 30 for p in places),
		"and they are laid out one below another")
	texts = [w for w in children(d) if isinstance(w, wx.StaticText)]
	check(all(w.GetSize().Width >= w.GetTextExtent(w.GetLabelText()).Width for w in texts),
		"with room for what they are called")
	labels = [w.GetLabel() for w in children(d) if isinstance(w, (wx.Button, wx.StaticText))]
	letters = [x[x.index("&") + 1].lower() for x in labels if "&" in x]
	check(len(letters) == len(set(letters)), "no letter is for two things")


script = looked
dialog.onNew(None)
check(store.load() == {}, "closing it keeps nothing")


def make(name, base=None, answer=(), test=False, **changes):
	def do(d):
		d.nameEdit.SetValue(name)
		if base is not None:
			d.baseChoice.SetSelection(d._bases.index(base))
			d.onBase(None)
			d.basis = d._values()
		for key, value in changes.items():
			d.spins[key].SetValue(value)
		if test:
			d.onTest(None)
		answers.extend(answer)
		d.onOk(None)
	return do


script = make("  ")
dialog.onNew(None)
check(messages == ["The voice needs a name."] and store.load() == {}, "it has to have a name")
messages.clear()
script = make("Zed", base="de:9", test=True, head=80)
dialog.onNew(None)
check(editors[-1].basis == store.defaults("de:9"), "another voice to start from sets everything as it is")
check(len(messages) == 1 and "choose OpenTV" in messages[0], "it is said why it cannot be heard")
check(store.load() == {"custom:1": ("Zed", "de:9", {"head": 80})}, "and OK keeps it")
check(dialog.voiceList.GetStrings() == ["Zed (German)"] and dialog.voiceList.GetSelection() == 0
	and dialog.deleteButton.IsEnabled(), "it is then in the list")
messages.clear()

# ---- and with OpenTV


class Synth:
	name = "opentv"
	voice = "it:4"

	def __init__(self):
		self.did = []

	def refreshVoices(self):
		self.did.append("refresh")

	def saveSettings(self):
		self.did.append("save " + self.voice)

	def previewVoice(self, base, settings):
		self.did.append((base, settings))


current = Synth()
script = make("abe", test=True, pitch=200)
dialog.onNew(None)
check(current.did[0] == ("it:4", dict(store.defaults("it:4"), pitch=200)) and cancelled,
	"a new one starts from the voice in use, and can be heard before it is kept")
check(current.did[1:] == ["refresh", "save custom:2"], "and then speaks")
check(dialog.voiceList.GetStrings() == ["abe (Italian)", "Zed (German)"]
	and dialog._selected() == "custom:2", "the list is in order, and on the new one")
current.did.clear()


def edited(d):
	check(d.GetTitle() == "Edit voice" and d.nameEdit.GetValue() == "abe" and d._base() == "it:4"
		and d.spins["pitch"].GetValue() == 200, "one that is edited is as it was left")
	make("ZED", answer=[wx.NO])(d)
	check(d.ended == wx.ID_CANCEL and "Zed already" in messages[-1], "a name that is taken is asked about")
	make("Abel")(d)


script = edited
dialog.onEdit(None)
check(store.load()["custom:2"].name == "Abel" and current.did == ["refresh", "save custom:2"],
	"and it can have another")
script = lambda d: check(d._base() == "it:4", "a new one starts from what the voice in use is made from")
dialog.onNew(None)

# ---- files

folder = tempfile.mkdtemp("-opentv-files")
path = os.path.join(folder, "voice.otv")


class FileDialog:
	made = []

	def __init__(self, parent, message, **kw):
		self.made.append(kw)

	def __enter__(self):
		return self

	def __exit__(self, *a):
		pass

	def ShowModal(self):
		return wx.ID_OK

	def GetPath(self):
		return path


realFile, wx.FileDialog = wx.FileDialog, FileDialog
dialog.onExport(None)
check(os.path.exists(path) and FileDialog.made[-1]["defaultFile"] == "Abel.otv", "a voice is exported")
dialog.onImport(None)
check(dialog.voiceList.GetStrings() == ["Abel (Italian)", "Abel (2) (Italian)", "Zed (German)"]
	or dialog.voiceList.GetStrings() == ["Abel (2) (Italian)", "Abel (Italian)", "Zed (German)"], "and imported")
check(store.load()[dialog._selected()].name == "Abel (2)", "and is what is selected")
messages.clear()
with open(path, "w") as f:
	f.write("no")
dialog.onImport(None)
check(messages == ["This is not an OpenTV voice."], "a file that is not one is said not to be")
wx.FileDialog = realFile

# ---- and away

answers[:] = [wx.NO]
dialog.onDelete(None)
check(len(store.load()) == 3, "a voice is not deleted without being sure")
while store.load():
	answers[:] = [wx.YES]
	dialog.onDelete(None)
check(dialog.voiceList.GetCount() == 0 and not dialog.editButton.IsEnabled() and dialog._selected() is None,
	"and all of them can be")
dialog.Destroy()
plugin.terminate()
check(frame.sysTrayIcon.toolsMenu.GetMenuItemCount() == 0, "the menu is as it was after it")

if len(sys.argv) > 2:
	shot = manager.VoiceEditorDialog(frame)
	shot.Move(-4000, 0)
	shot.ShowWithoutActivating()
	for _ in range(20):
		wx.Yield()
	size = shot.GetSize()
	bitmap = wx.Bitmap(size.width, size.height)
	dc = wx.MemoryDC(bitmap)
	import ctypes
	ctypes.windll.user32.PrintWindow(
		ctypes.c_void_p(shot.GetHandle()), ctypes.c_void_p(int(dc.GetHandle())), 0)
	dc.SelectObject(wx.NullBitmap)
	bitmap.SaveFile(sys.argv[2], wx.BITMAP_TYPE_PNG)
	shot.Destroy()

frame.Destroy()
print("all passed" if not T.failures else "FAILED")
sys.exit(1 if T.failures else 0)
