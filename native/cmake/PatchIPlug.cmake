# iPlug2 has one MIDI output. This gives it two, one for each hand: an IMidiMsg says which with its
# mPort, and that becomes the VST 3 event bus or the CLAP note port it is sent on.

# Puts `new` in the place of `old` everywhere in a file of iPlug2, once. Stops if it isn't there: then
# iPlug2 has changed and this has to be looked at again.
function(spacemin_replace file old new)
  file(READ "${IPLUG2_DIR}/IPlug/${file}" text)
  string(FIND "${text}" "${new}" done)
  if(NOT done EQUAL -1)
    return()
  endif()
  string(FIND "${text}" "${old}" found)
  if(found EQUAL -1)
    message(FATAL_ERROR "IPlug/${file} no longer has: ${old}")
  endif()
  string(REPLACE "${old}" "${new}" text "${text}")
  file(WRITE "${IPLUG2_DIR}/IPlug/${file}" "${text}")
endfunction()

spacemin_replace(IPlugMidi.h
  "uint8_t mStatus, mData1, mData2;"
  "uint8_t mStatus, mData1, mData2, mPort = 0;")

spacemin_replace(VST3/IPlugVST3_ProcessorBase.h
  [[pPlug->addEventOutput(STR16("MIDI Output"), VST3_NUM_MIDI_OUT_CHANS);]]
  [[{ pPlug->addEventOutput(STR16("Left hand"), 16); pPlug->addEventOutput(STR16("Right hand"), 16); }]])
spacemin_replace(VST3/IPlugVST3_ProcessorBase.cpp "0 /*bus id*/" "msg.mPort /*bus id*/")
# Controllers and bends are made without a bus, in an event that is used again and again.
spacemin_replace(VST3/IPlugVST3_ProcessorBase.cpp
  "toAdd.sampleOffset = msg.mOffset;"
  "toAdd.busIndex = msg.mPort, toAdd.sampleOffset = msg.mOffset;")

spacemin_replace(CLAP/IPlugCLAP.cpp "PLUG_DOES_MIDI_OUT ? 1 : 0" "PLUG_DOES_MIDI_OUT ? 2 : 0")
spacemin_replace(CLAP/IPlugCLAP.cpp
  [[ClapNameCopy(pInfo->name, "MIDI Output");]]
  [[ClapNameCopy(pInfo->name, index == 0 ? "Left hand" : "Right hand");]])
spacemin_replace(CLAP/IPlugCLAP.cpp
  "note_event { header, -1, 0,  channel"
  "note_event { header, -1, msg.mPort,  channel")
spacemin_replace(CLAP/IPlugCLAP.cpp
  "midi_event { header, 0, { status"
  "midi_event { header, msg.mPort, { status")

# A menu without room below its control opens above it. iPlug2 lets it lie over the control, under the
# mouse, and then letting go of the button picks an entry: the menu is gone before it is seen.
spacemin_replace(../IGraphics/Platforms/IGraphicsWin.cpp
  "if (TrackPopupMenu(hMenu, TPM_LEFTALIGN, cPos.x, cPos.y, 0, mPlugWnd, 0))"
  "TPMPARAMS around{sizeof(TPMPARAMS), {cPos.x, cPos.y - static_cast<LONG>(bounds.H() * scale), cPos.x + static_cast<LONG>(bounds.W() * scale), cPos.y}}\\;
    if (TrackPopupMenuEx(hMenu, TPM_LEFTALIGN | TPM_VERTICAL, cPos.x, cPos.y, mPlugWnd, &around))")
