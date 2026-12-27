# OpenTV for NVDA: the voice manager.
# This file is covered by the GNU General Public License, version 2 or later.

"""NVDA menu, Tools, OpenTV Voice Manager: make voices, change them, and send them
to other people.

A voice is made out of one that OpenTV has, by changing what it is like: how large
the head is, how breathy it is, where its formants are.  It is then in NVDA's list
of voices with the others.  What there is to change, and how far, is asked of the
library, so nothing here knows one setting from another.

The two dialogs are laid out after the ones that Mason's DECtalk add-on
has for DECtalk's voices, https://github.com/masonasons/DECTalkNVDA.
"""

# NVDA ran on Python 3.7 until 2024.1, which cannot evaluate "int | None".
from __future__ import annotations

import globalPluginHandler
import globalVars
import gui
import speech
import synthDriverHandler
import wx
from gui import guiHelper, nvdaControls
from logHandler import log

try:
	from synthDrivers import _opentv, _opentvVoices
except Exception:
	_opentv = _opentvVoices = None
	log.error("OpenTV: the voice manager has no driver to go with", exc_info=True)

TITLE = "OpenTV Voice Manager"
WILDCARD = "OpenTV voice (*.otv)|*.otv"


def _synth():
	"""OpenTV, if it is what NVDA is speaking with."""
	synth = synthDriverHandler.getSynth()
	return synth if synth is not None and synth.name == "opentv" else None


def _complain(parent, error):
	gui.messageBox(str(error), TITLE, wx.OK | wx.ICON_ERROR, parent)


class GlobalPlugin(globalPluginHandler.GlobalPlugin):
	def __init__(self):
		super().__init__()
		self._item = None
		self._dialog = None
		# There are no files to be had from the sign-in screen, or to be written.
		if _opentv is None or globalVars.appArgs.secure or not _opentv.isAvailable():
			return
		self._item = gui.mainFrame.sysTrayIcon.toolsMenu.Append(
			wx.ID_ANY, "OpenTV &Voice Manager...", "Make voices for OpenTV",
		)
		gui.mainFrame.sysTrayIcon.Bind(wx.EVT_MENU, self._onManager, self._item)

	def terminate(self):
		super().terminate()
		if self._item is not None:
			try:
				gui.mainFrame.sysTrayIcon.toolsMenu.Remove(self._item)
			except Exception:
				log.debugWarning("OpenTV: the menu went first", exc_info=True)

	def _onManager(self, evt):
		if self._dialog:
			# It is false once the window has gone.
			self._dialog.Raise()
			self._dialog.SetFocus()
			return
		gui.mainFrame.prePopup()
		try:
			self._dialog = VoiceManagerDialog(gui.mainFrame)
			self._dialog.Show()
		except Exception:
			log.error("OpenTV: the voice manager did not open", exc_info=True)
			_complain(gui.mainFrame, "The voice manager could not be opened. NVDA's log says why.")
		finally:
			gui.mainFrame.postPopup()


class VoiceManagerDialog(wx.Dialog):
	"""The custom voices, and what can be done with them."""

	def __init__(self, parent):
		super().__init__(parent, title=TITLE)
		main = wx.BoxSizer(wx.VERTICAL)
		helper = guiHelper.BoxSizerHelper(self, orientation=wx.VERTICAL)
		self.voiceList = helper.addLabeledControl(
			"Custom &voices:", wx.ListBox, choices=[], size=(340, 180))
		self.voiceList.Bind(wx.EVT_LISTBOX_DCLICK, self.onEdit)
		self.voiceList.Bind(wx.EVT_KEY_DOWN, self.onListKey)
		buttons = guiHelper.ButtonHelper(wx.HORIZONTAL)
		self.newButton = buttons.addButton(self, label="&New...")
		self.editButton = buttons.addButton(self, label="&Edit...")
		self.deleteButton = buttons.addButton(self, label="&Delete")
		self.exportButton = buttons.addButton(self, label="E&xport...")
		self.importButton = buttons.addButton(self, label="&Import...")
		for button, do in (
			(self.newButton, self.onNew),
			(self.editButton, self.onEdit),
			(self.deleteButton, self.onDelete),
			(self.exportButton, self.onExport),
			(self.importButton, self.onImport),
		):
			button.Bind(wx.EVT_BUTTON, do)
		helper.addItem(buttons)
		helper.addDialogDismissButtons(self.CreateButtonSizer(wx.CLOSE))
		main.Add(helper.sizer, border=guiHelper.BORDER_FOR_DIALOGS, flag=wx.ALL | wx.EXPAND)
		self.Bind(wx.EVT_BUTTON, lambda evt: self.Destroy(), id=wx.ID_CLOSE)
		self.Bind(wx.EVT_CLOSE, lambda evt: self.Destroy())
		self.SetEscapeId(wx.ID_CLOSE)
		self._ids = []
		self._refresh()
		self.SetSizerAndFit(main)
		self.CentreOnScreen()
		self.voiceList.SetFocus()

	def _refresh(self, select=None):
		"""List the voices as NVDA does, with the language each speaks."""
		voices = sorted(
			_opentvVoices.load().items(), key=lambda item: (item[1].name.casefold(), item[0]))
		self._ids = [voiceId for voiceId, _record in voices]
		self.voiceList.Set([
			"%s (%s)" % (r.name, _opentv.languageName(r.base.partition(":")[0]))
			for _voiceId, r in voices
		])
		if voices:
			self.voiceList.SetSelection(self._ids.index(select) if select in self._ids else 0)
		for button in (self.editButton, self.deleteButton, self.exportButton):
			button.Enable(bool(voices))
		# What Enter does in the list.
		(self.editButton if voices else self.newButton).SetDefault()

	def _selected(self) -> str | None:
		at = self.voiceList.GetSelection()
		return self._ids[at] if at != wx.NOT_FOUND else None

	def _tellSynth(self, use=None):
		"""Have the synthesizer take up what has changed, and speak with a voice."""
		synth = _synth()
		if synth is None:
			return
		try:
			synth.refreshVoices()
			if use is not None:
				synthDriverHandler.changeVoice(synth, use)
			synth.saveSettings()
		except Exception:
			log.error("OpenTV: the driver did not take up a change of voices", exc_info=True)

	def _edit(self, voiceId):
		dialog = VoiceEditorDialog(self, voiceId)
		try:
			return dialog.savedId if dialog.ShowModal() == wx.ID_OK else None
		finally:
			dialog.Destroy()

	def onNew(self, evt):
		saved = self._edit(None)
		if saved is not None:
			self._refresh(select=saved)
			self._tellSynth(use=saved)
		self.voiceList.SetFocus()

	def onEdit(self, evt):
		voiceId = self._selected()
		if voiceId is None:
			return
		saved = self._edit(voiceId)
		if saved is not None:
			self._refresh(select=saved)
			self._tellSynth()
		self.voiceList.SetFocus()

	def onListKey(self, evt):
		if evt.GetKeyCode() == wx.WXK_DELETE and not evt.HasAnyModifiers():
			self.onDelete(evt)
		else:
			evt.Skip()

	def onDelete(self, evt):
		voiceId = self._selected()
		if voiceId is None:
			return
		name = _opentvVoices.load()[voiceId].name
		if gui.messageBox(
			"Delete the voice %s?" % name, TITLE,
			wx.YES_NO | wx.NO_DEFAULT | wx.ICON_WARNING, self,
		) != wx.YES:
			return
		at = self._ids.index(voiceId)
		try:
			_opentvVoices.delete(voiceId)
		except _opentvVoices.VoiceError as e:
			_complain(self, e)
			return
		left = self._ids[:at] + self._ids[at + 1:]
		self._refresh(select=left[min(at, len(left) - 1)] if left else None)
		self._tellSynth()
		self.voiceList.SetFocus()

	def onExport(self, evt):
		voiceId = self._selected()
		if voiceId is None:
			return
		# A name can have in it what a file's cannot.
		name = "".join(
			"_" if c in '<>:"/\\|?*' else c for c in _opentvVoices.load()[voiceId].name)
		with wx.FileDialog(
			self, "Export voice", wildcard=WILDCARD, defaultFile=name + _opentvVoices.EXTENSION,
			style=wx.FD_SAVE | wx.FD_OVERWRITE_PROMPT,
		) as dialog:
			if dialog.ShowModal() != wx.ID_OK:
				return
			path = dialog.GetPath()
		try:
			_opentvVoices.exportVoice(voiceId, path)
		except _opentvVoices.VoiceError as e:
			_complain(self, e)

	def onImport(self, evt):
		with wx.FileDialog(
			self, "Import voice", wildcard=WILDCARD, style=wx.FD_OPEN | wx.FD_FILE_MUST_EXIST,
		) as dialog:
			if dialog.ShowModal() != wx.ID_OK:
				return
			path = dialog.GetPath()
		try:
			voiceId = _opentvVoices.importVoice(path)
		except _opentvVoices.VoiceError as e:
			_complain(self, e)
			return
		self._refresh(select=voiceId)
		self._tellSynth()
		self.voiceList.SetFocus()


class VoiceEditorDialog(wx.Dialog):
	"""One voice: its name, the voice it is made from, and everything there is to set,
	with a button that says something in it as it stands."""

	def __init__(self, parent, voiceId=None):
		super().__init__(
			parent, title="New voice" if voiceId is None else "Edit voice",
			style=wx.DEFAULT_DIALOG_STYLE | wx.RESIZE_BORDER,
		)
		self.voiceId = voiceId
		self.savedId = None
		if voiceId is not None:
			record = _opentvVoices.load()[voiceId]
			name, base, values = record.name, record.base, _opentvVoices.values(voiceId)
		else:
			name, base = "", self._baseInUse()
			values = _opentvVoices.defaults(base)

		main = wx.BoxSizer(wx.VERTICAL)
		top = guiHelper.BoxSizerHelper(self, orientation=wx.VERTICAL)
		self.nameEdit = top.addLabeledControl("&Name:", wx.TextCtrl, value=name)
		self.nameEdit.SetMaxLength(_opentvVoices.MAX_NAME)
		self._bases = list(_opentvVoices.libraryVoices())
		self.baseChoice = top.addLabeledControl(
			"&Base voice:", wx.Choice, choices=[_opentvVoices.label(b) for b in self._bases])
		self.baseChoice.SetSelection(self._bases.index(base))
		self.baseChoice.Bind(wx.EVT_CHOICE, self.onBase)
		main.Add(top.sizer, border=guiHelper.BORDER_FOR_DIALOGS, flag=wx.ALL | wx.EXPAND)

		panel = wx.ScrolledWindow(self, size=(440, 340), style=wx.VSCROLL | wx.TAB_TRAVERSAL)
		panel.SetScrollRate(0, 12)
		groups = wx.BoxSizer(wx.VERTICAL)
		self.spins = {}
		group = helper = None
		for p in _opentv.params():
			if p.group != group:
				group = p.group
				sizer = wx.StaticBoxSizer(wx.VERTICAL, panel, label=group)
				helper = guiHelper.BoxSizerHelper(sizer.GetStaticBox(), sizer=sizer)
				groups.Add(sizer, border=6, flag=wx.ALL | wx.EXPAND)
			unit = {"%": "%", "": ""}.get(p.unit, " " + p.unit)
			self.spins[p.key] = helper.addLabeledControl(
				"%s (%d to %d%s):" % (p.name, p.min, p.max, unit),
				nvdaControls.SelectOnFocusSpinCtrl, min=p.min, max=p.max, initial=values[p.key],
			)
		panel.SetSizer(groups)
		main.Add(panel, proportion=1, border=guiHelper.BORDER_FOR_DIALOGS, flag=wx.LEFT | wx.RIGHT | wx.EXPAND)

		bottom = wx.BoxSizer(wx.HORIZONTAL)
		self.testButton = wx.Button(self, label="&Test")
		self.testButton.Bind(wx.EVT_BUTTON, self.onTest)
		bottom.Add(self.testButton)
		bottom.AddStretchSpacer()
		bottom.Add(self.CreateButtonSizer(wx.OK | wx.CANCEL))
		main.Add(bottom, border=guiHelper.BORDER_FOR_DIALOGS, flag=wx.ALL | wx.EXPAND)
		self.Bind(wx.EVT_BUTTON, self.onOk, id=wx.ID_OK)
		# Alt+T from anywhere, the spin boxes included, which are in a window of their own.
		self.SetAcceleratorTable(wx.AcceleratorTable([
			(wx.ACCEL_ALT, ord("T"), self.testButton.GetId()),
		]))
		self.SetSizerAndFit(main)
		self.CentreOnScreen()
		self.nameEdit.SetFocus()

	@staticmethod
	def _baseInUse() -> str:
		"""What a new voice starts from: the voice that is speaking, if it is OpenTV's."""
		synth = _synth()
		voice = synth.voice if synth is not None else None
		record = _opentvVoices.load().get(voice)
		if record is not None:
			voice = record.base
		voices = _opentvVoices.libraryVoices()
		return voice if voice in voices else next(iter(voices))

	def _base(self) -> str:
		return self._bases[self.baseChoice.GetSelection()]

	def _values(self) -> dict:
		return {key: spin.GetValue() for key, spin in self.spins.items()}

	def onBase(self, evt):
		"""Another voice to start from is a fresh start."""
		for key, value in _opentvVoices.defaults(self._base()).items():
			self.spins[key].SetValue(value)

	def onTest(self, evt):
		synth = _synth()
		if synth is None:
			gui.messageBox(
				"To hear the voice, choose OpenTV as NVDA's synthesizer.",
				TITLE, wx.OK | wx.ICON_INFORMATION, self,
			)
			return
		try:
			speech.cancelSpeech()
			synth.previewVoice(self._base(), self._values())
		except Exception:
			log.error("OpenTV: the voice could not be tried", exc_info=True)

	def onOk(self, evt):
		name = self.nameEdit.GetValue().strip()
		if not name:
			_complain(self, "The voice needs a name.")
			self.nameEdit.SetFocus()
			return
		try:
			other = _opentvVoices.find(name)
			if other is not None and other != self.voiceId and gui.messageBox(
				"There is a voice called %s already. Replace it?" % _opentvVoices.load()[other].name,
				TITLE, wx.YES_NO | wx.NO_DEFAULT | wx.ICON_WARNING, self,
			) != wx.YES:
				self.nameEdit.SetFocus()
				return
			self.savedId = _opentvVoices.save(self.voiceId, name, self._base(), self._values())
		except _opentvVoices.VoiceError as e:
			_complain(self, e)
			return
		self.EndModal(wx.ID_OK)
