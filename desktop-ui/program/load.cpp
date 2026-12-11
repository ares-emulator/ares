auto Program::identify(const string& filename) -> std::shared_ptr<Emulator> {
  Program::Guard guard;

  std::vector<std::shared_ptr<Emulator>> matches;

  for(auto& system : mia::identify(filename)) {
    for(auto& emulator : emulators) {
      if(!emulator->configuration.visible) continue;
      if(emulator->name != system) continue;

      if(std::ranges::find(matches, emulator) == matches.end()) {
        matches.push_back(emulator);
      }
    }
  }

  if(matches.size() == 1)  return matches.front();

  if(matches.size() > 1) {
    if(kiosk) {
      error({"Multiple possible game types detected for: ", Location::file(filename), "\n\n",});
      return {};
    }

    std::vector<string> buttons;
    for(auto& emulator : matches) buttons.push_back(emulator->name);
    buttons.push_back("Cancel");

    auto choice = MessageDialog().setTitle(ares::Name).setText({
      "Filename: ", Location::file(filename), "\n\n",
      "Multiple possible systems were detected.\n",
      "Please choose which system to launch this file with."
    }).setAlignment(presentation).question(buttons);

    for(auto& emulator : matches) {
      if(emulator->name == choice) return emulator;
    }

    return {};
  }

  // No matches → existing error path
  if(kiosk) {
    error({"unable to determine game type for: ", Location::file(filename)});
  } else {
    MessageDialog().setTitle(ares::Name).setText({
      "Filename: ", Location::file(filename), "\n\n"
      "Unable to determine what type of game this file is.\n"
      "Please use the load menu to choose the appropriate game system instead."
    }).setAlignment(presentation).error();
  }

  return {};
}

/// Loads an emulator and, optionally, a ROM from the given location.
auto Program::load(std::shared_ptr<Emulator> emulator, string location) -> bool {
  Program::Guard guard;
  unload();

  ::emulator = emulator;

  // For arcade systems, show the game browser dialog as we're using MAME-compatible roms
  if(emulator->arcade() && !location) {
    gameBrowserWindow.show(emulator);

    // Temporarily pretend that the load failed to prevent crash
    // The browser dialog will call load() again when necessary
    ::emulator.reset();
    return false;
  }

  return load(location);
}

/// Loads a ROM for an already-loaded emulator.
auto Program::load(string location) -> bool {
  Program::Guard guard;
  if(settings.developer.debugServerEnabled) {
    nall::GDB::server.reset();
  }

  if(!emulator->load(location)) {
    emulator.reset();
    inputSettings.refreshTargets();
    if(inputSettings.visible()) inputSettings.systemChange();
    if(settings.video.adaptiveSizing && !ruby::video.fullScreen() && !presentation.fullScreen()) {
      presentation.resizeWindow();
    }
    presentation.showIcon(true);
    return false;
  }
  location = emulator->game->location;

  //this is a safeguard warning in case the user loads their games from a read-only location:
  string savesPath = settings.paths.saves;
  if(!savesPath) savesPath = Location::path(location);
  if(!directory::writable(savesPath)) {
    if(kiosk) {
      showMessage({
        "Current save path is read-only; progress may be lost. Save location: ", savesPath
      });
    } else {
      MessageDialog().setTitle(ares::Name).setText({
        "The current save path is read-only; please choose a writable save path now.\n"
        "Otherwise, any in-game progress will be lost once this game is unloaded!\n\n"
        "Current save location: ", savesPath
      }).warning();
    }
  }

  paletteUpdate();
  runAheadUpdate();
  presentation.loadEmulator();
  presentation.showIcon(false);
  if(settings.video.adaptiveSizing && !ruby::video.fullScreen() && !presentation.fullScreen()) {
    presentation.resizeWindow();
  }
  if(toolsWindowConstructed) {
    manifestViewer.reload();
    cheatEditor.reload();
    memoryEditor.reload();
    graphicsViewer.reload();
    streamManager.reload();
    propertiesViewer.reload();
    traceLogger.reload();
    tapeViewer.reload();
  }
  state = {};  //reset hotkey state slot to 1
  awaitGdbHandshake = settings.developer.debugServerEnabled && settings.boot.awaitGDBClient;
  if(settings.boot.debugger) {
    pause(true);
    if(toolsWindowConstructed) toolsWindow.show("Tracer");
    presentation.setFocused();
  } else if(awaitGdbHandshake) {
    // The handshake gate is separate from a user triggered pause
    pause(false);
  } else {
    pause(false);
  }

  showMessage({"Loaded ", Location::prefix(location)});

  if(settings.developer.debugServerEnabled) {
    nall::GDB::server.open(settings.developer.debugServerPort, settings.developer.debugServerUseIPv4);
    // A TCP connection alone must not release the first instruction.
    nall::GDB::server.onClientConnectCallback = {};
  }

  //update recent games list
  for(s32 index = 7; index >= 0; index--) {
    settings.recent.game[index + 1] = settings.recent.game[index];
  }
  settings.recent.game[0] = {emulator->name, ";", location};
  presentation.loadEmulators();

  inputSettings.refreshTargets(true);
  if(inputSettings.visible()) inputSettings.systemChange();

  configuration = emulator->root->attribute("configuration");

  if(program.startSaveStateSlot) {
    if(stateLoad(program.startSaveStateSlot.integer())) {
      state.slot = program.startSaveStateSlot.integer();
    }
  }

  return true;
}

auto Program::unload() -> void {
  Program::Guard guard;
  if(!emulator) return;

  awaitGdbHandshake = false;
  nall::GDB::server.close();
  nall::GDB::server.reset();

  settings.save();
  clearUndoStates();
  showMessage({"Unloaded ", Location::prefix(emulator->game->location)});
  emulator->unload();
  screens.clear();
  streams.clear();
  emulator.reset();
  inputSettings.refreshTargets();
  if(inputSettings.visible()) inputSettings.systemChange();
  rewindReset();
  presentation.unloadEmulator();
  if(toolsWindowConstructed) {
    toolsWindow.setVisible(false);
    manifestViewer.unload();
    cheatEditor.unload();
    memoryEditor.unload();
    graphicsViewer.unload();
    streamManager.unload();
    propertiesViewer.unload();
    traceLogger.unload();
    tapeViewer.unload();
  }
  if(gameBrowserWindowConstructed) gameBrowserWindow.setVisible(false);
  message.text = "";
  configuration = "";
  ruby::video.clear();
  ruby::audio.clear();
}
