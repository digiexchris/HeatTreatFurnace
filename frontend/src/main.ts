// Furnace frontend entry point

// Initialize router
import { navigate, initRouter } from './router.js';

// WebSocket connection
import { cancelStop, changeAddress, connect, disconnect, manualConnect, sendTimeScale, showAddress } from './websocket.js';
import { dismissStopSent, showUnit } from './ui/statusbar.js';
import { initColors } from './chart/colors.js';
import { initEquipment } from './equipment.js';
import { setUnit } from './units.js';

// Commands
import { sendCommand, loadProfile, clearProfile, setTemperature, setMode, calibrateCurrent, learnCurrent, initSimulatedConditions, initSimulatedFaults } from './commands.js';

// Chart functions
import { loadChartHistory, resetZoom, slideChart, toggleAutoScroll } from './chart/dashboard.js';
import { initJump } from './chart/jump.js';
import { togglePreview } from './chart/preview.js';

// View functions
import { loadProfileList, deleteProfile } from './views/profiles.js';
import { createProfile, editProfile, downloadProfile, saveProfile, cancelEdit, setEditorUnit, initEditor } from './views/editor.js';
import { initLogs, loadLogsList } from './views/logs.js';
import { downloadBackup, initBackup } from './views/backup.js';
import { discardPreferences, initPreferences, savePreferences } from './views/preferences.js';
import { loadSystem, toggleWsLog, clearLog, initWsLogState, uploadFirmware } from './views/system.js';
import { loadAboutInfo } from './views/about.js';

// Initialize on load
window.addEventListener('load', () => {
  // First, before anything is added to the page
  initEquipment();
  initColors();
  initPreferences();
  initBackup();
  showUnit();
  initWsLogState();
  initEditor();
  initSimulatedFaults();
  initSimulatedConditions();
  initJump();
  initLogs();
  initRouter();
  navigate();
  connect();
  window.setTimeout(() => { void loadChartHistory(); }, 500);
  
  // Time scale slider event listener
  const slider = document.getElementById('timeScaleSlider') as HTMLInputElement | null;
  if (slider) {
    slider.addEventListener('input', () => {
      const scale = parseFloat(slider.value);
      const label = document.getElementById('timeScaleLabel');
      if (label) label.textContent = `${scale.toFixed(1)}x`;
    });
    slider.addEventListener('change', () => {
      const scale = parseFloat(slider.value);
      sendTimeScale(scale);
    });
  }
});

// Expose handlers used by HTML onclick attributes to the global scope
declare global {
  interface Window {
    sendCommand: typeof sendCommand;
    manualConnect: typeof manualConnect;
    disconnect: typeof disconnect;
    cancelStop: typeof cancelStop;
    changeAddress: typeof changeAddress;
    showAddress: typeof showAddress;
    dismissStopSent: typeof dismissStopSent;
    loadProfile: typeof loadProfile;
    clearProfile: typeof clearProfile;
    setTemperature: typeof setTemperature;
    createProfile: typeof createProfile;
    editProfile: typeof editProfile;
    saveProfile: typeof saveProfile;
    cancelEdit: typeof cancelEdit;
    downloadProfile: typeof downloadProfile;
    setEditorUnit: typeof setEditorUnit;
    deleteProfile: typeof deleteProfile;
    loadProfileList: typeof loadProfileList;
    togglePreview: typeof togglePreview;
    loadLogsList: typeof loadLogsList;
    discardPreferences: typeof discardPreferences;
    savePreferences: typeof savePreferences;
    downloadBackup: typeof downloadBackup;
    loadSystem: typeof loadSystem;
    loadAboutInfo: typeof loadAboutInfo;
    resetZoom: typeof resetZoom;
    slideChart: typeof slideChart;
    toggleAutoScroll: typeof toggleAutoScroll;
    uploadFirmware: typeof uploadFirmware;
    toggleWsLog: typeof toggleWsLog;
    clearLog: typeof clearLog;
    setMode: typeof setMode;
    calibrateCurrent: typeof calibrateCurrent;
    learnCurrent: typeof learnCurrent;
    setUnit: typeof setUnit;
  }
}

Object.assign(window, {
  sendCommand,
  manualConnect,
  disconnect,
  cancelStop,
  changeAddress,
  showAddress,
  dismissStopSent,
  loadProfile,
  clearProfile,
  setTemperature,
  createProfile,
  editProfile,
  saveProfile,
  cancelEdit,
  downloadProfile,
  setEditorUnit,
  deleteProfile,
  loadProfileList,
  togglePreview,
  loadLogsList,
  discardPreferences,
  savePreferences,
  downloadBackup,
  loadSystem,
  loadAboutInfo,
  resetZoom,
  slideChart,
  toggleAutoScroll,
  uploadFirmware,
  toggleWsLog,
  clearLog,
  setMode,
  calibrateCurrent,
  learnCurrent,
  setUnit,
});

export {};
