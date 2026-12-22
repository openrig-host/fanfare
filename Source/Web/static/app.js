/**
 * Fanfare Stage Companion - Tablet HUD Logic (1024x600 Landscape Tuned)
 * "Front Panel" skin: dark/bright themes, hold-to-fire panic, WS latency echo.
 * Real-time bidirectional WebSocket client and stage UI controller.
 */

(function () {
  'use strict';

  // --- Note Conversion Helpers for Yamaha 88 Keys (A0 = 21, C8 = 108) ---
  const NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"];
  function midiToNoteName(midiNum) {
    if (midiNum === undefined || midiNum === null || midiNum < 0 || midiNum > 127) return "?";
    const octave = Math.floor(midiNum / 12) - 1;
    const note = NOTE_NAMES[midiNum % 12];
    return `${note}${octave}`;
  }

  // Stage-tape zone colors: distinct, muted, legible on dark and bright panels
  const ZONE_COLORS = [
    { bg: "#3d6fa8", border: "#6d9bd1" }, // Slate Blue
    { bg: "#3d8f5a", border: "#6dbd87" }, // Stage Green
    { bg: "#b0862e", border: "#d9ac52" }, // Brass Amber
    { bg: "#7a5aa8", border: "#a385d1" }, // Purple
    { bg: "#a84840", border: "#d17a70" }, // Brick Red
    { bg: "#2e8a8f", border: "#5cb8bd" }, // Teal
    { bg: "#8f7426", border: "#bd9c4a" }, // Gold
    { bg: "#5f6a74", border: "#8b96a0" }  // Steel
  ];

  // --- State ---
  let ws = null;
  let wsConnected = false;
  let reconnectDelayMs = 1000;
  let reconnectTimerId = null;
  let pingIntervalId = null;
  let activeDragKey = null;
  const clientId = Math.random().toString(36).slice(2, 10);

  let authToken = '';
  (function initAuthToken() {
    try {
      const params = new URLSearchParams(window.location.search || '');
      const urlToken = (params.get('token') || '').trim();
      if (urlToken) {
        authToken = urlToken;
        try { sessionStorage.setItem('fanfareSessionToken', authToken); } catch (e) {}
        params.delete('token');
        const cleanQuery = params.toString();
        const cleanUrl = window.location.pathname + (cleanQuery ? `?${cleanQuery}` : '') + (window.location.hash || '');
        if (window.history && window.history.replaceState) {
          window.history.replaceState(null, '', cleanUrl);
        }
      } else {
        try { authToken = sessionStorage.getItem('fanfareSessionToken') || ''; } catch (e) {}
      }
    } catch (e) {}
  })();

  function apiFetch(url, options) {
    const opts = Object.assign({}, options || {});
    const headers = Object.assign({}, opts.headers || {});
    if (authToken) {
      headers['X-Fanfare-Token'] = authToken;
    }
    opts.headers = headers;
    opts.credentials = 'same-origin';
    return fetch(url, opts);
  }

  // --- i18n: strings served by the host via GET /api/i18n ---
  let i18nLang = 'en';
  let i18nStrings = {};
  let i18nFetchInFlight = false;
  let forceMixerRebuild = false;
  let syncFullscreenLabelFn = null;

  function t(key, fallback) {
    const v = i18nStrings[key];
    return (typeof v === 'string' && v.length > 0) ? v : fallback;
  }

  function tf(key, fallback, params) {
    let s = t(key, fallback);
    if (params) {
      Object.keys(params).forEach((k) => {
        s = s.split('{' + k + '}').join(String(params[k]));
      });
    }
    return s;
  }

  function applyI18nToDom() {
    document.querySelectorAll('[data-i18n]').forEach((el) => {
      const key = el.getAttribute('data-i18n');
      if (!el.dataset.i18nFallback) el.dataset.i18nFallback = el.textContent;
      el.textContent = t(key, el.dataset.i18nFallback);
    });
    document.querySelectorAll('[data-i18n-title]').forEach((el) => {
      const key = el.getAttribute('data-i18n-title');
      if (!el.dataset.i18nTitleFallback) el.dataset.i18nTitleFallback = el.title;
      el.title = t(key, el.dataset.i18nTitleFallback);
    });
    document.querySelectorAll('[data-i18n-placeholder]').forEach((el) => {
      const key = el.getAttribute('data-i18n-placeholder');
      if (!el.dataset.i18nPlaceholderFallback) el.dataset.i18nPlaceholderFallback = el.placeholder;
      el.placeholder = t(key, el.dataset.i18nPlaceholderFallback);
    });
    document.documentElement.setAttribute('lang', i18nLang);
  }

  async function fetchI18n() {
    if (i18nFetchInFlight) return;
    i18nFetchInFlight = true;
    try {
      const res = await apiFetch('/api/i18n');
      if (res.ok) {
        const data = await res.json();
        if (data && typeof data.lang === 'string') {
          i18nLang = data.lang;
          i18nStrings = data.strings || {};
          applyI18nToDom();
          rerenderDynamicText();
        }
      }
    } catch (e) {}
    i18nFetchInFlight = false;
  }

  function rerenderDynamicText() {
    try {
      if (typeof syncFullscreenLabelFn === 'function') syncFullscreenLabelFn();
      applyHudTheme(document.documentElement.getAttribute('data-theme') || 'dark');
      updateStatus(currentStatus);
      updateNotepad(notepadData);
      forceMixerRebuild = true;
      updateMixer(mixerData);
      if (currentMp3State) updateMp3Player(currentMp3State);
    } catch (e) {}
  }

  let currentStatus = {
    activePreset: "DEFAULT SONG",
    setlist: [],
    activeSetlistIndex: -1,
    isPreloaded: false,
    isPreloading: false,
    preloadName: "",
    preloadIndex: -1,
    cpuLoad: 0,
    ramMb: 0,
    underruns: 0,
    slots: [],
    quickNotes: "",
    quickNotesTitle: "Notes"
  };

  let notepadData = {
    tabs: [
      { title: "Chords", content: "" },
      { title: "Lyrics", content: "" },
      { title: "Notes", content: "" }
    ],
    activeTabIndex: 0,
    fontSize: 20,
    isMonospace: true,
    isLiveLocked: true
  };

  let mixerData = {
    slots: [],
    masterFoh: 0.8,
    masterIem: 0.8
  };

  // --- DOM Elements ---
  const banner = document.getElementById('connectionBanner');
  const connectionText = document.getElementById('connectionText');
  const latencyIndicator = document.getElementById('latencyIndicator');
  const cpuVal = document.getElementById('cpuVal');
  const xrunVal = document.getElementById('xrunVal');
  const thermalPill = document.getElementById('thermalPill');
  const wakeLockPill = document.getElementById('wakeLockPill');

  const songHeroCenter = document.getElementById('songHeroCenter');
  const currentSongTitle = document.getElementById('currentSongTitle');
  const songPosBadge = document.getElementById('songPosBadge');
  const upNextPill = document.getElementById('upNextPill');
  const upNextLabel = document.getElementById('upNextLabel');
  const nextSongName = document.getElementById('nextSongName');
  const preloadDot = document.getElementById('preloadDot');
  const hudPrevBtn = document.getElementById('hudPrevBtn');
  const hudNextBtn = document.getElementById('hudNextBtn');
  const hudNextBtnText = document.getElementById('hudNextBtnText');

  const setlistFastStrip = document.getElementById('setlistFastStrip');
  const queuePreloadStatus = document.getElementById('queuePreloadStatus');
  const activeSlotsCount = document.getElementById('activeSlotsCount');
  const songSlotsGrid = document.getElementById('songSlotsGrid');
  const keyboardZonesContainer = document.getElementById('keyboardZonesContainer');
  const quickNotesContent = document.getElementById('quickNotesContent');
  const quickNotesHeader = document.getElementById('quickNotesHeader');
  const clockDisplay = document.getElementById('clockDisplay');

  // Song Bubbles Grid Elements
  const songsBubblesGrid = document.getElementById('songsBubblesGrid');
  const songsTabCount = document.getElementById('songsTabCount');
  const songSearchInput = document.getElementById('songSearchInput');
  const songsCategoriesBar = document.getElementById('songsCategoriesBar');
  const songSortBtn = document.getElementById('songSortBtn');

  let currentLibrarySongs = [];
  let selectedTag = 'ALL';
  let searchFilterQuery = '';
  let sortMode = 'ALPHA'; // 'ALPHA' | 'FAVORITES' | 'CATEGORY'

  // Vertical Meters & Clip LEDs
  const vMeterFohL = document.getElementById('vMeterFohL');
  const vMeterFohR = document.getElementById('vMeterFohR');
  const vMeterIemL = document.getElementById('vMeterIemL');
  const vMeterIemR = document.getElementById('vMeterIemR');
  const clipLedFoh = document.getElementById('clipLedFoh');
  const clipLedIem = document.getElementById('clipLedIem');

  // Notepad
  const notepadTabs = document.getElementById('notepadTabs');
  const notepadTextarea = document.getElementById('notepadTextarea');
  const notepadLiveViewer = document.getElementById('notepadLiveViewer');
  const notepadFormatBar = document.getElementById('notepadFormatBar');
  const notepadTextControls = document.getElementById('notepadTextControls');
  const notepadPdfControls = document.getElementById('notepadPdfControls');
  const notepadPdfContainer = document.getElementById('notepadPdfContainer');
  const notepadPdfStage = document.getElementById('notepadPdfStage');
  const notepadPdfFrame = document.getElementById('notepadPdfFrame');
  const pdfModeToggleBtn = document.getElementById('pdfModeToggleBtn');
  const pdfZoomOutBtn = document.getElementById('pdfZoomOutBtn');
  const pdfZoomInBtn = document.getElementById('pdfZoomInBtn');
  const pdfZoomDisplay = document.getElementById('pdfZoomDisplay');
  const pdfFitBtn = document.getElementById('pdfFitBtn');
  const pdfNightBtn = document.getElementById('pdfNightBtn');
  const pdfExpandBtn = document.getElementById('pdfExpandBtn');
  const pdfOpenNativeLink = document.getElementById('pdfOpenNativeLink');
  const pdfFloatingBar = document.getElementById('pdfFloatingBar');
  const pdfFloatOutBtn = document.getElementById('pdfFloatOutBtn');
  const pdfFloatFitBtn = document.getElementById('pdfFloatFitBtn');
  const pdfFloatInBtn = document.getElementById('pdfFloatInBtn');
  const pdfFloatNightBtn = document.getElementById('pdfFloatNightBtn');
  const pdfFloatExitBtn = document.getElementById('pdfFloatExitBtn');
  const fontDecBtn = document.getElementById('fontDecBtn');
  const fontIncBtn = document.getElementById('fontIncBtn');
  const fontSizeDisplay = document.getElementById('fontSizeDisplay');
  const monoToggleBtn = document.getElementById('monoToggleBtn');
  const editLockBtn = document.getElementById('editLockBtn');

  const pdfUiState = {
    preferChart: true,
    zoom: 1.0,
    nightMode: false,
    fullscreen: false,
    loadedKey: ''
  };

  // Mixer
  const mixerStrips = document.getElementById('mixerStrips');
  const masterFohFill = document.getElementById('masterFohFill');
  const masterFohHandle = document.getElementById('masterFohHandle');
  const masterFohVal = document.getElementById('masterFohVal');
  const masterIemFill = document.getElementById('masterIemFill');
  const masterIemHandle = document.getElementById('masterIemHandle');
  const masterIemVal = document.getElementById('masterIemVal');

  // --- WebSocket Connection ---
  function scheduleReconnect() {
    if (reconnectTimerId !== null) return;
    const delay = reconnectDelayMs;
    reconnectDelayMs = Math.min(8000, Math.round(reconnectDelayMs * 1.5));
    reconnectTimerId = setTimeout(() => {
      reconnectTimerId = null;
      connectWebSocket();
    }, delay);
  }

  function connectWebSocket() {
    if (reconnectTimerId !== null) {
      clearTimeout(reconnectTimerId);
      reconnectTimerId = null;
    }

    const protocol = window.location.protocol === 'https:' ? 'wss:' : 'ws:';
    const host = window.location.host || 'localhost:8080';
    const wsUrl = `${protocol}//${host}/ws` + (authToken ? `?token=${encodeURIComponent(authToken)}` : '');

    if (ws && (ws.readyState === WebSocket.OPEN || ws.readyState === WebSocket.CONNECTING)) {
      try {
        ws.onclose = null;
        ws.onerror = null;
        ws.close();
      } catch (e) {}
    }

    try {
      ws = new WebSocket(wsUrl);
    } catch (e) {
      handleDisconnect();
      scheduleReconnect();
      return;
    }

    ws.onopen = () => {
      wsConnected = true;
      reconnectDelayMs = 1000;
      if (banner) banner.className = 'connection-banner connected';
      if (connectionText) connectionText.innerText = t('hud:connected', 'CONNECTED TO FANFARE');
      if (latencyIndicator) latencyIndicator.innerText = t('hud:wsConnected', 'WS: CONNECTED');
      
      sendWsMessage({ type: 'get_status' });
      sendWsMessage({ type: 'get_notepad' });
      sendWsMessage({ type: 'get_mixer' });
      fetchMp3Status();

      if (pingIntervalId) clearInterval(pingIntervalId);
      pingIntervalId = setInterval(() => {
        if (wsConnected) sendWsMessage({ type: 'ping', time: Date.now(), cid: clientId });
      }, 5000);
    };

    ws.onmessage = (event) => {
      try {
        const msg = JSON.parse(event.data);
        handleIncomingMessage(msg);
      } catch (err) {
        console.error('Failed to parse WS message:', err);
      }
    };

    ws.onerror = () => {
      handleDisconnect();
    };

    ws.onclose = () => {
      handleDisconnect();
      scheduleReconnect();
    };
  }

  function handleDisconnect() {
    wsConnected = false;
    activeDragKey = null;
    if (banner) banner.className = 'connection-banner disconnected';
    if (connectionText) connectionText.innerText = t('hud:reconnecting', 'DISCONNECTED \u00b7 RECONNECTING TO FANFARE...');
    if (latencyIndicator) latencyIndicator.innerText = t('hud:wsOffline', 'WS: OFFLINE');
    if (pingIntervalId) {
      clearInterval(pingIntervalId);
      pingIntervalId = null;
    }
  }

  function sendWsMessage(obj) {
    if (ws && ws.readyState === WebSocket.OPEN) {
      ws.send(JSON.stringify(obj));
      return true;
    }
    return false;
  }

  function escapeHtml(str) {
    return String(str == null ? '' : str)
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;')
      .replace(/"/g, '&quot;')
      .replace(/'/g, '&#39;');
  }

  // --- Message Handling ---
  function handleIncomingMessage(msg) {
    switch (msg.type) {
      case 'status':
        updateStatus(msg.data);
        break;

      case 'meter':
        updateVerticalMeters(msg);
        break;

      case 'setlist_changed':
        if (msg.status) updateStatus(msg.status);
        break;

      case 'notepad':
        updateNotepad(msg.data);
        break;

      case 'mixer':
        updateMixer(msg.data);
        break;

      case 'mp3':
        updateMp3Player(msg.data);
        break;

      case 'mp3_download_status':
        if (djYtStatusMsg) {
          djYtStatusMsg.style.display = 'block';
          djYtStatusMsg.innerText = msg.status;
          if (msg.status && msg.status.includes('complete')) {
            setTimeout(() => { if (djYtStatusMsg) djYtStatusMsg.style.display = 'none'; }, 4000);
          }
        }
        break;

      case 'pong':
        if (msg.time && latencyIndicator && (!msg.cid || msg.cid === clientId)) {
          const latency = Date.now() - msg.time;
          // Ignore echoes belonging to another tablet's clock (broadcast pong)
          if (latency >= 0 && latency < 10000) {
            latencyIndicator.innerText = `WS: ${latency}ms`;
          }
        }
        break;
    }
  }

  // --- UI Update Routines ---
  function updateStatus(status) {
    if (!status) return;
    currentStatus = { ...currentStatus, ...status };

    // Host language changed under us: re-fetch the served strings.
    if (status.lang && status.lang !== i18nLang) {
      fetchI18n();
    }

    // 1. Current Song Hero Title & Host Version
    if (currentSongTitle) {
      currentSongTitle.innerText = currentStatus.activePreset || "DEFAULT SONG";
    }
    const hostVersionPill = document.getElementById('hostVersionPill');
    if (hostVersionPill && currentStatus.hostVersion) {
      hostVersionPill.innerText = `Fanfare v${currentStatus.hostVersion}`;
    }

    if (cpuVal) cpuVal.innerText = `${Math.round(currentStatus.cpuLoad || 0)}%`;
    if (xrunVal) xrunVal.innerText = currentStatus.underruns || 0;
    if (thermalPill) {
      const thermOn = Boolean(currentStatus.thermalAlert);
      thermalPill.classList.toggle('hidden', !thermOn);
      if (thermOn && currentStatus.thermalText) {
        thermalPill.innerText = currentStatus.thermalText;
      }
    }

    // 2. Setlist Position & Preload Glow
    const setlist = currentStatus.setlist || [];
    const activeIdx = currentStatus.activeSetlistIndex !== undefined ? currentStatus.activeSetlistIndex : 0;
    const isPreloaded = Boolean(currentStatus.isPreloaded);
    const isPreloading = Boolean(currentStatus.isPreloading);
    const preloadIdx = currentStatus.preloadIndex !== undefined ? currentStatus.preloadIndex : (activeIdx + 1);

    if (songPosBadge) {
      if (setlist.length > 0) {
        songPosBadge.innerText = activeIdx >= 0
          ? tf('hud:songPosFormat', 'SONG {current} OF {total}', { current: activeIdx + 1, total: setlist.length })
          : tf('hud:setlistCountFormat', 'SETLIST / {total} SONGS', { total: setlist.length });
      } else {
        songPosBadge.innerText = t('hud:singleSong', 'SINGLE SONG');
      }
    }

    // Up Next Tile & Next Button Highlighting
    if (nextSongName && upNextPill) {
      if (setlist.length > 0) {
        if (preloadIdx >= 0 && preloadIdx < setlist.length) {
          nextSongName.innerText = setlist[preloadIdx];
          if (currentStatus.nextSetlistSongMissing) {
            upNextPill.className = "up-next-pill";
            upNextLabel.innerText = t('hud:missing', 'MISSING:');
          } else if (isPreloaded) {
            upNextPill.className = "up-next-pill preloaded";
            upNextLabel.innerText = t('hud:readyNext', 'READY NEXT:');
          } else if (isPreloading) {
            upNextPill.className = "up-next-pill";
            upNextLabel.innerText = t('hud:loadingNext', 'LOADING NEXT:');
          } else {
            upNextPill.className = "up-next-pill";
            upNextLabel.innerText = t('hud:upNext', 'NEXT:');
          }
        } else {
          nextSongName.innerText = t('hud:endOfSet', '- END OF SET -');
          upNextPill.className = "up-next-pill";
          upNextLabel.innerText = t('hud:statusLabel', 'STATUS:');
        }
      } else {
        nextSongName.innerText = t('hud:noSetlistLoaded', '- NO SETLIST LOADED -');
        upNextPill.className = "up-next-pill";
        if (upNextLabel) upNextLabel.innerText = t('hud:statusLabel', 'STATUS:');
      }
    }

    if (preloadDot) {
      if (isPreloaded) {
        preloadDot.className = "preload-status-dot preloaded";
        preloadDot.title = tf('hud:preloadedTitle', 'Preloaded: {name}', { name: currentStatus.preloadName || t('hud:ready', 'Ready') });
      } else if (isPreloading) {
        preloadDot.className = "preload-status-dot loading";
        preloadDot.title = t('hud:preloadingTitle', 'Preloading in background...');
      } else {
        preloadDot.className = "preload-status-dot";
        preloadDot.title = t('hud:noPreloadTitle', 'No preload in flight');
      }
    }

    if (hudPrevBtn) hudPrevBtn.disabled = !(currentStatus.hasPreviousSetlistSong ?? (activeIdx > 0));

    // Hero Next Button Glow
    if (hudNextBtn) {
      hudNextBtn.disabled = preloadIdx < 0;
      hudNextBtn.classList.toggle('ready', isPreloaded);
      if (hudNextBtnText) {
        hudNextBtnText.innerText = isPreloaded ? t('hud:nextReady', 'NEXT (READY)') : t('hud:next', 'NEXT');
      }
    }

    if (songHeroCenter) {
      songHeroCenter.classList.toggle('preloaded', isPreloaded);
    }

    if (queuePreloadStatus) {
      if (isPreloaded) {
        queuePreloadStatus.innerText = t('hud:nextReadyBadge', 'NEXT READY');
        queuePreloadStatus.style.color = 'var(--accent-green-bright)';
      } else if (isPreloading) {
        queuePreloadStatus.innerText = t('hud:preloadingDsp', 'PRELOADING DSP...');
        queuePreloadStatus.style.color = 'var(--accent-amber)';
      } else {
        queuePreloadStatus.innerText = tf('hud:songsLoadedFormat', '{count} SONGS LOADED', { count: setlist.length });
        queuePreloadStatus.style.color = 'var(--accent-cyan)';
      }
    }

    if (songsTabCount) {
      songsTabCount.innerText = tf('hud:songsCountFormat', '{count} SONGS', { count: setlist.length });
    }

    // 3. Render Setlist Fast Strip on Stage HUD
    renderSetlistFastStrip(setlist, activeIdx, isPreloaded, isPreloading, preloadIdx);

    // 4. Update Library Songs & Render Songs Grid (Tab 2)
    if (status.librarySongs && Array.isArray(status.librarySongs)) {
      currentLibrarySongs = status.librarySongs;
      renderSongsCategoriesBar(currentLibrarySongs);
    }
    renderSongsBubblesGrid();

    // 5. Render Song Instruments & Yamaha 88-Key Zone Map
    renderSongSlotsAndZones(currentStatus.slots || []);

    // 6. Update Quick Notepad Preview
    if (quickNotesContent) {
      if (currentStatus.quickNotes && currentStatus.quickNotes.trim().length > 0) {
        quickNotesContent.innerHTML = parseStageNotes(currentStatus.quickNotes);
      } else {
        quickNotesContent.innerHTML = "<span style='color: var(--text-dim);'>" + escapeHtml(t('hud:noChordCharts', "No chord charts or notes for this song. Tap 'OPEN FULL NOTEPAD' to add notes.")) + "</span>";
      }
    }
    if (quickNotesHeader && currentStatus.quickNotesTitle) {
      quickNotesHeader.innerText = tf('hud:previewFormat', '{title} PREVIEW', { title: currentStatus.quickNotesTitle.toUpperCase() });
    }
  }

  // --- Render Setlist Fast Strip on Stage HUD ---
  function renderSetlistFastStrip(setlist, activeIdx, isPreloaded, isPreloading, preloadIdx) {
    if (!setlistFastStrip) return;
    setlistFastStrip.innerHTML = '';

    if (setlist.length === 0) {
      setlistFastStrip.innerHTML = '<div style="color: var(--text-dim); font-size: 11px; padding: 4px;">' + escapeHtml(t('hud:noSetlistMessage', 'No setlist loaded. Load a setlist in Fanfare.')) + '</div>';
      return;
    }

    setlist.forEach((song, idx) => {
      const chip = document.createElement('div');
      chip.className = 'queue-song-chip';

      const isActive = (idx === activeIdx);
      const isNextPreloaded = (isPreloaded && (idx === preloadIdx || (preloadIdx < 0 && idx === activeIdx + 1)));
      const isNextPreloading = (isPreloading && (idx === preloadIdx || (preloadIdx < 0 && idx === activeIdx + 1)));

      if (isActive) {
        chip.classList.add('active');
      } else if (isNextPreloaded) {
        chip.classList.add('preloaded');
      } else if (isNextPreloading) {
        chip.classList.add('preloading');
      }

      let badgeText = tf('hud:songNumberFormat', 'SONG {n}', { n: idx + 1 });
      if (isActive) badgeText = t('hud:live', 'LIVE');
      else if (isNextPreloaded) badgeText = t('hud:ready', 'READY');
      else if (isNextPreloading) badgeText = t('hud:loading', 'LOADING');

      const safeSong = escapeHtml(song);
      chip.innerHTML = `
        <div class="queue-chip-top">
          <span class="queue-chip-num">#${idx + 1}</span>
          <span class="queue-chip-badge">${badgeText}</span>
        </div>
        <div class="queue-chip-title" title="${safeSong}">${safeSong}</div>
      `;

      chip.onclick = () => {
        sendWsMessage({ type: 'select_setlist', index: idx });
      };

      setlistFastStrip.appendChild(chip);
    });
  }

  // --- Sound Tag Detection & Color Mapping ---
  const SOUND_TAG_COLORS = {
    'PIANO': { bg: 'var(--bg-sunken)', border: 'var(--tag-piano)', text: 'var(--tag-piano)' },
    'B3 ORGAN': { bg: 'var(--bg-sunken)', border: 'var(--tag-organ)', text: 'var(--tag-organ)' },
    'SYNTH / PAD': { bg: 'var(--bg-sunken)', border: 'var(--tag-synth)', text: 'var(--tag-synth)' },
    'BRASS / HORNS': { bg: 'var(--bg-sunken)', border: 'var(--tag-brass)', text: 'var(--tag-brass)' },
    'SOLO': { bg: 'var(--bg-sunken)', border: 'var(--tag-solo)', text: 'var(--tag-solo)' },
    'STRINGS': { bg: 'var(--bg-sunken)', border: 'var(--tag-strings)', text: 'var(--tag-strings)' },
    'PERCUSSION': { bg: 'var(--bg-sunken)', border: 'var(--tag-perc)', text: 'var(--tag-perc)' },
    'CORE SONGS': { bg: 'var(--bg-sunken)', border: 'var(--tag-core)', text: 'var(--tag-core)' },
    'CORE SETUPS': { bg: 'var(--bg-sunken)', border: 'var(--tag-core)', text: 'var(--tag-core)' }
  };

  function detectInstrumentColor(name) {
    const n = (name || '').toLowerCase();
    if (n.includes('piano') || n.includes('wurl') || n.includes('rhodes') || n.includes('grand') || n.includes('steinway') || n.includes('keys') || n.includes('gentleman') || n.includes('maverick') || n.includes('noire') || n.includes('pianoverse'))
      return 'var(--tag-piano)';
    if (n.includes('organ') || n.includes('b3') || n.includes('leslie') || n.includes('blue3'))
      return 'var(--tag-organ)';
    if (n.includes('brass') || n.includes('horn') || n.includes('sax') || n.includes('trumpet') || n.includes('centerfold'))
      return 'var(--tag-brass)';
    if (n.includes('synth') || n.includes('lead') || n.includes('pad') || n.includes('juno') || n.includes('arp') || n.includes('zenology') || n.includes('5080') || n.includes('wolf') || n.includes('beds') || n.includes('rebell'))
      return 'var(--tag-synth)';
    if (n.includes('sample') || n.includes('perc') || n.includes('marimba') || n.includes('drum') || n.includes('clap') || n.includes('snap'))
      return 'var(--tag-perc)';
    if (n.includes('solo'))
      return 'var(--tag-solo)';
    return 'var(--tag-core)';
  }

  // --- Render Tag Filter Bar ---
  function renderSongsCategoriesBar(songs) {
    if (!songsCategoriesBar) return;
    
    // Count tags across all songs
    const tagCounts = { 'ALL': songs.length };
    let favCount = 0;

    songs.forEach(s => {
      if (s.isFavorite) favCount++;
      const tags = s.tags || [];
      tags.forEach(t => {
        if (t !== 'FAVORITES') {
          tagCounts[t] = (tagCounts[t] || 0) + 1;
        }
      });
    });

    songsCategoriesBar.innerHTML = '';

    // ALL button
    const allBtn = document.createElement('button');
    allBtn.className = `cat-pill-btn ${selectedTag === 'ALL' ? 'active' : ''}`;
    allBtn.innerText = tf('hud:allFormat', 'ALL ({count})', { count: songs.length });
    allBtn.onclick = () => {
      selectedTag = 'ALL';
      renderSongsCategoriesBar(songs);
      renderSongsBubblesGrid();
    };
    songsCategoriesBar.appendChild(allBtn);

    // FAVORITES button (if any)
    if (favCount > 0 || songs.some(s => s.isFavorite)) {
      const favBtn = document.createElement('button');
      favBtn.className = `cat-pill-btn ${selectedTag === 'FAVORITES' ? 'active' : ''}`;
      favBtn.innerText = tf('hud:favoritesFormat', 'FAVORITES ({count})', { count: favCount });
      favBtn.onclick = () => {
        selectedTag = 'FAVORITES';
        renderSongsCategoriesBar(songs);
        renderSongsBubblesGrid();
      };
      songsCategoriesBar.appendChild(favBtn);
    }

    // Other tag buttons (sorted by most popular)
    const sortedTags = Object.keys(tagCounts)
      .filter(t => t !== 'ALL' && t !== 'FAVORITES')
      .sort((a, b) => tagCounts[b] - tagCounts[a]);

    sortedTags.forEach(tag => {
      const tagBtn = document.createElement('button');
      tagBtn.className = `cat-pill-btn ${selectedTag === tag ? 'active' : ''}`;
      
      const colorStyle = SOUND_TAG_COLORS[tag];
      if (colorStyle && selectedTag !== tag) {
        tagBtn.style.borderLeft = `3px solid ${colorStyle.border}`;
      }

      tagBtn.innerText = `${tag} (${tagCounts[tag]})`;
      tagBtn.onclick = () => {
        selectedTag = tag;
        renderSongsCategoriesBar(songs);
        renderSongsBubblesGrid();
      };
      songsCategoriesBar.appendChild(tagBtn);
    });
  }

  // --- Render SONGS Bubbles / Buttons Grid (Tab 2) ---
  function renderSongsBubblesGrid() {
    if (!songsBubblesGrid) return;
    songsBubblesGrid.innerHTML = '';

    let songs = [...(currentLibrarySongs || [])];

    // Fallback to setlist if library songs not yet populated
    if (songs.length === 0 && currentStatus.setlist && currentStatus.setlist.length > 0) {
      songs = currentStatus.setlist.map((name, i) => ({
        name: name,
        category: 'SETLIST',
        isFavorite: false,
        tags: ['SETLIST'],
        path: name,
        index: i
      }));
    }

    // 1. Filter by Selected Tag
    if (selectedTag === 'FAVORITES') {
      songs = songs.filter(s => s.isFavorite);
    } else if (selectedTag !== 'ALL') {
      songs = songs.filter(s => {
        const tList = s.tags || [];
        return tList.some(t => t.toUpperCase() === selectedTag.toUpperCase()) ||
               (s.category && s.category.toUpperCase() === selectedTag.toUpperCase());
      });
    }

    // 2. Filter by Search Query
    if (searchFilterQuery) {
      songs = songs.filter(s => {
        const nameMatch = s.name && s.name.toLowerCase().includes(searchFilterQuery);
        const catMatch = s.category && s.category.toLowerCase().includes(searchFilterQuery);
        const tagMatch = (s.tags || []).some(t => t.toLowerCase().includes(searchFilterQuery));
        return nameMatch || catMatch || tagMatch;
      });
    }

    // 3. Sort Songs
    if (sortMode === 'FAVORITES') {
      songs.sort((a, b) => {
        if (a.isFavorite && !b.isFavorite) return -1;
        if (!a.isFavorite && b.isFavorite) return 1;
        return (a.name || '').localeCompare(b.name || '');
      });
    } else if (sortMode === 'CATEGORY') {
      songs.sort((a, b) => {
        const catA = a.category || 'GENERAL';
        const catB = b.category || 'GENERAL';
        if (catA !== catB) return catA.localeCompare(catB);
        return (a.name || '').localeCompare(b.name || '');
      });
    } else {
      // Default: Alphabetical
      songs.sort((a, b) => (a.name || '').localeCompare(b.name || ''));
    }

    if (songsTabCount) {
      songsTabCount.innerText = tf('hud:songsCountFormat', '{count} SONGS', { count: songs.length });
    }

    if (songs.length === 0) {
      songsBubblesGrid.innerHTML = '<div style="color: var(--text-dim); font-size: 14px; padding: 20px; text-align: center; grid-column: 1 / -1;">' + escapeHtml(t('hud:noMatchingSongs', 'No matching songs found for this tag or filter.')) + '</div>';
      return;
    }

    const activePresetName = (currentStatus.activePreset || '').trim().toLowerCase();

    songs.forEach((song) => {
      const btn = document.createElement('div');
      btn.className = 'song-bubble-btn';

      const songName = song.name || t('hud:untitled', 'Untitled');
      const songNameLower = songName.trim().toLowerCase();
      const isActive = (activePresetName.length > 0 && songNameLower === activePresetName);
      const accentColor = detectInstrumentColor(songName);
      const safeSongName = escapeHtml(songName);
      const safeCategory = escapeHtml(song.category || 'SONG');

      if (isActive) {
        btn.classList.add('active');
      }

      let badgeText = 'SELECT';
      if (isActive) badgeText = 'LIVE';
      else if (song.isFavorite) badgeText = 'FAV';

      // Sound tag chips
      const soundTags = (song.tags || []).filter(t => t !== 'FAVORITES' && t !== 'GENERAL');
      let tagsHtml = '';
      soundTags.forEach(t => {
        const tStyle = SOUND_TAG_COLORS[t] || { bg: 'var(--bg-sunken)', border: 'var(--hairline-strong)', text: 'var(--text-dim)' };
        tagsHtml += `<span class="sound-tag-chip" style="background-color: ${tStyle.bg}; border-color: ${tStyle.border}; color: ${tStyle.text}">${escapeHtml(t)}</span>`;
      });

      btn.innerHTML = `
        <div class="bubble-accent-strip" style="background-color: ${accentColor};"></div>
        
        <div class="bubble-info-col">
          <div class="bubble-meta-row">
            <span class="bubble-cat-tag">${safeCategory}</span>
            <button class="bubble-fav-btn ${song.isFavorite ? 'is-fav' : ''}" title="${escapeHtml(t('hud:toggleFavoriteTitle', 'Toggle Favorite'))}">${escapeHtml(t('hud:fav', 'FAV'))}</button>
          </div>

          <div class="bubble-title" title="${safeSongName}">${safeSongName}</div>

          <div class="bubble-tags-row">
            ${tagsHtml}
          </div>
        </div>

        <div class="bubble-action-pillar">
          <button class="btn-bubble-action btn-bubble-queue" title="${escapeHtml(t('hud:addToSetlistTitle', 'Add to end of the active setlist'))}">${escapeHtml(t('hud:addToSet', '+ SET'))}</button>
          <button class="btn-bubble-action btn-bubble-play ${isActive ? 'is-live' : ''}" title="${escapeHtml(t('hud:activateNowTitle', 'Activate Immediately'))}">${isActive ? escapeHtml(t('hud:live', 'LIVE')) : escapeHtml(t('hud:select', 'SELECT'))}</button>
        </div>
      `;

      // Star toggle click handler (prevents song loading)
      const favBtn = btn.querySelector('.bubble-fav-btn');
      if (favBtn) {
        favBtn.onclick = (e) => {
          e.stopPropagation();
          song.isFavorite = !song.isFavorite;
          favBtn.classList.toggle('is-fav', song.isFavorite);
          sendWsMessage({ type: 'toggle_favorite', path: song.path || song.fullPath || songName });
          renderSongsCategoriesBar(currentLibrarySongs);
        };
      }

      // Queue button click handler
      const queueBtn = btn.querySelector('.btn-bubble-queue');
      if (queueBtn) {
        queueBtn.onclick = (e) => {
          e.stopPropagation();
          sendWsMessage({ type: 'queue_song', path: song.path || song.fullPath || songName });
          queueBtn.innerText = t('hud:added', 'ADDED');
          queueBtn.classList.add('queued');
          setTimeout(() => {
            if (queueBtn) {
              queueBtn.innerText = t('hud:addToSet', '+ SET');
              queueBtn.classList.remove('queued');
            }
          }, 1500);
        };
      }

      // Play / Select button click handler
      const playBtn = btn.querySelector('.btn-bubble-play');
      if (playBtn) {
        playBtn.onclick = (e) => {
          e.stopPropagation();
          sendWsMessage({ type: 'load_song', path: song.path || song.fullPath || songName });
        };
      }

      // Whole card click handler: load song
      btn.onclick = () => {
        sendWsMessage({ type: 'load_song', path: song.path || song.fullPath || songName });
      };

      songsBubblesGrid.appendChild(btn);
    });
  }

  // --- Render Song Instruments Cards & Yamaha 88-Key Zones ---
  function renderSongSlotsAndZones(slots) {
    const validSlots = (slots || []).filter(s => s && s.name && s.name.trim() !== "");

    if (activeSlotsCount) {
      activeSlotsCount.innerText = tf('hud:activeCountFormat', '{count} Active', { count: validSlots.length });
    }

    // 1. Render Song Instrument Slot Cards
    if (songSlotsGrid) {
      songSlotsGrid.innerHTML = '';
      if (validSlots.length === 0) {
        songSlotsGrid.innerHTML = '<div style="color: var(--text-dim); font-size: 11px; padding: 4px;">' + escapeHtml(t('hud:noInstruments', 'No instruments in song.')) + '</div>';
      } else {
        validSlots.forEach((slot, i) => {
          const colorTheme = ZONE_COLORS[i % ZONE_COLORS.length];
          const card = document.createElement('div');
          card.className = 'song-slot-card';
          card.style.borderLeftColor = colorTheme.bg;

          const lowName = midiToNoteName(slot.lowNote !== undefined ? slot.lowNote : 0);
          const highName = midiToNoteName(slot.highNote !== undefined ? slot.highNote : 127);
          const safeSlotName = escapeHtml(slot.name);

          card.innerHTML = `
            <div class="slot-card-left">
              <span class="slot-card-title" title="${safeSlotName}">${i + 1}. ${safeSlotName}</span>
              <span class="slot-range-tag">${lowName}-${highName}</span>
            </div>
            <div class="slot-card-controls">
              <button class="slot-mute-btn ${!slot.fohEnabled ? 'muted' : ''}" data-slot="${slot.index}" data-type="foh">
                ${escapeHtml(t('hud:foh', 'FOH'))}
              </button>
              <button class="slot-mute-btn ${!slot.iemEnabled ? 'muted' : ''}" data-slot="${slot.index}" data-type="iem">
                ${escapeHtml(t('hud:iem', 'IEM'))}
              </button>
            </div>
          `;
          songSlotsGrid.appendChild(card);
        });

        // Slot Mute Click Handlers
        songSlotsGrid.querySelectorAll('.slot-mute-btn').forEach(btn => {
          btn.onclick = () => {
            const slotIdx = parseInt(btn.getAttribute('data-slot'));
            const type = btn.getAttribute('data-type');
            const isMuted = btn.classList.contains('muted');
            sendWsMessage({ type: 'set_slot_mute', slot: slotIdx, channel: type, enabled: isMuted });
            btn.classList.toggle('muted');
          };
        });
      }
    }

    // 2. Render Yamaha 88-Key Zone Map (A0 = MIDI 21 to C8 = MIDI 108)
    if (keyboardZonesContainer) {
      keyboardZonesContainer.innerHTML = '';
      if (validSlots.length === 0) {
        keyboardZonesContainer.innerHTML = '<div style="color: var(--text-dim); font-size: 10px; padding: 6px; text-align: center;">' + escapeHtml(t('hud:allKeysReady', 'All 88 Keys Ready')) + '</div>';
      } else {
        const TOTAL_KEYS = 87.0; // 108 - 21
        validSlots.forEach((slot, i) => {
          const colorTheme = ZONE_COLORS[i % ZONE_COLORS.length];
          const lowMidi = Math.max(21, slot.lowNote !== undefined ? slot.lowNote : 21);
          const highMidi = Math.min(108, slot.highNote !== undefined ? slot.highNote : 108);

          const leftPercent = ((lowMidi - 21) / TOTAL_KEYS) * 100.0;
          const widthPercent = Math.max(3.0, ((highMidi - lowMidi + 1) / TOTAL_KEYS) * 100.0);

          const lowName = midiToNoteName(slot.lowNote !== undefined ? slot.lowNote : 21);
          const highName = midiToNoteName(slot.highNote !== undefined ? slot.highNote : 108);

          const zoneBar = document.createElement('div');
          zoneBar.className = 'key-zone-bar';
          zoneBar.style.left = `${leftPercent}%`;
          zoneBar.style.width = `${widthPercent}%`;
          zoneBar.style.backgroundColor = colorTheme.bg;
          zoneBar.style.border = `1px solid ${colorTheme.border}`;

          zoneBar.innerHTML = `
            <span class="zone-title">${escapeHtml(slot.name)}</span>
            <span class="zone-range-text">${lowName}-${highName}</span>
          `;
          keyboardZonesContainer.appendChild(zoneBar);
        });
      }
    }
  }

  // --- Real-time Vertical VU Meters (Logarithmic dB Response) ---
  function updateVerticalMeters(meter) {
    if (vMeterFohL && meter.fohL !== undefined) vMeterFohL.style.height = `${Math.min(100, Math.max(0, meter.fohL * 100))}%`;
    if (vMeterFohR && meter.fohR !== undefined) vMeterFohR.style.height = `${Math.min(100, Math.max(0, meter.fohR * 100))}%`;
    if (vMeterIemL && meter.iemL !== undefined) vMeterIemL.style.height = `${Math.min(100, Math.max(0, meter.iemL * 100))}%`;
    if (vMeterIemR && meter.iemR !== undefined) vMeterIemR.style.height = `${Math.min(100, Math.max(0, meter.iemR * 100))}%`;
    
    // Clip LED Indicators
    if (clipLedFoh) {
      const isClipped = (meter.fohL >= 0.98 || meter.fohR >= 0.98);
      clipLedFoh.classList.toggle('clipped', isClipped);
    }
    if (clipLedIem) {
      const isClipped = (meter.iemL >= 0.98 || meter.iemR >= 0.98);
      clipLedIem.classList.toggle('clipped', isClipped);
    }

    if (cpuVal && meter.cpu !== undefined) cpuVal.innerText = `${Math.round(meter.cpu)}%`;
    if (xrunVal && meter.underruns !== undefined) xrunVal.innerText = meter.underruns;
    if (thermalPill && meter.thermalAlert !== undefined) {
      const thermOn = Boolean(meter.thermalAlert);
      thermalPill.classList.toggle('hidden', !thermOn);
      if (thermOn && meter.thermalText) {
        thermalPill.innerText = meter.thermalText;
      }
    }
  }

  // --- Stage Notes & Chord Markdown Parser ---
  function parseStageNotes(text) {
    if (!text || typeof text !== 'string') return '';
    
    // 1. Escape HTML special characters safely
    let html = text
      .replace(/&/g, '&amp;')
      .replace(/</g, '&lt;')
      .replace(/>/g, '&gt;');

    // 2. Color Tags: [blue], [green], [yellow], [amber], [white], [red], [purple], [magenta], [cyan]
    html = html.replace(/\[blue\]([\s\S]*?)\[\/blue\]/gi, '<span class="note-color-blue">$1</span>');
    html = html.replace(/\[cyan\]([\s\S]*?)\[\/cyan\]/gi, '<span class="note-color-blue">$1</span>');
    html = html.replace(/\[green\]([\s\S]*?)\[\/green\]/gi, '<span class="note-color-green">$1</span>');
    html = html.replace(/\[yellow\]([\s\S]*?)\[\/yellow\]/gi, '<span class="note-color-yellow">$1</span>');
    html = html.replace(/\[amber\]([\s\S]*?)\[\/amber\]/gi, '<span class="note-color-yellow">$1</span>');
    html = html.replace(/\[white\]([\s\S]*?)\[\/white\]/gi, '<span class="note-color-white">$1</span>');
    html = html.replace(/\[red\]([\s\S]*?)\[\/red\]/gi, '<span class="note-color-red">$1</span>');
    html = html.replace(/\[purple\]([\s\S]*?)\[\/purple\]/gi, '<span class="note-color-purple">$1</span>');
    html = html.replace(/\[magenta\]([\s\S]*?)\[\/magenta\]/gi, '<span class="note-color-purple">$1</span>');

    // 3. Bold: **text** or [b]text[/b] or [bold]text[/bold]
    html = html.replace(/\*\*([\s\S]*?)\*\*/g, '<strong class="note-bold">$1</strong>');
    html = html.replace(/\[b\]([\s\S]*?)\[\/b\]/gi, '<strong class="note-bold">$1</strong>');
    html = html.replace(/\[bold\]([\s\S]*?)\[\/bold\]/gi, '<strong class="note-bold">$1</strong>');

    // 4. Italic: *text*
    html = html.replace(/\*([^\*\n]+)\*/g, '<em class="note-italic">$1</em>');

    // 5. Chords inside square brackets: [C#m7], [Am], [G/B], [F#m7], [Bbmaj7], [Dsus4], etc.
    html = html.replace(/\[([A-G][b#]?(?:maj|min|m|dim|aug|sus|add|\d)*(?:\/[A-G][b#]?)?)\]/g, '<span class="note-chord-badge">$1</span>');
    html = html.replace(/\[chord\]([\s\S]*?)\[\/chord\]/gi, '<span class="note-chord-badge">$1</span>');

    // 6. Section Headers: # Section, ## Section, ### Section
    html = html.replace(/^### (.*$)/gim, '<div class="note-h3">$1</div>');
    html = html.replace(/^## (.*$)/gim, '<div class="note-h2">$1</div>');
    html = html.replace(/^# (.*$)/gim, '<div class="note-h1">$1</div>');

    // 7. Preserve newlines
    html = html.replace(/\n/g, '<br>');

    return html;
  }

  // --- Notepad Handling ---
  function updateNotepad(data) {
    if (!data) return;
    const prevTabs = notepadData.tabs || [];
    const nextTabs = data.tabs || [];
    const isTypingInNotepad = (!notepadData.isLiveLocked && document.activeElement === notepadTextarea);

    // If the user is actively typing on this tablet, keep their local activeTabIndex and live textarea buffer
    // so server broadcast echoes never jump the caret or rebuild buttons mid-word.
    if (isTypingInNotepad) {
      const localActive = notepadData.activeTabIndex;
      const localText = notepadTextarea ? notepadTextarea.value : '';
      notepadData = { ...notepadData, ...data, activeTabIndex: localActive };
      if (notepadData.tabs && notepadData.tabs[localActive]) {
        notepadData.tabs[localActive] = { ...notepadData.tabs[localActive], content: localText };
      }
    } else {
      notepadData = { ...notepadData, ...data };
    }

    const tabsStructureChanged =
      prevTabs.length !== nextTabs.length ||
      prevTabs.some((t, i) => (t.title || '') !== ((nextTabs[i] && nextTabs[i].title) || ''));

    if (notepadTabs && (tabsStructureChanged || notepadTabs.children.length === 0)) {
      notepadTabs.innerHTML = '';
      (notepadData.tabs || []).forEach((tab, idx) => {
        const btn = document.createElement('button');
        btn.className = `np-tab-btn ${idx === notepadData.activeTabIndex ? 'active' : ''}`;
        btn.innerText = tab.title || tf('hud:tabFormat', 'Tab {n}', { n: idx + 1 });
        btn.onclick = () => {
          notepadData.activeTabIndex = idx;
          Array.from(notepadTabs.children).forEach((b, bIdx) => b.classList.toggle('active', bIdx === idx));
          renderNotepadContent(true);
          sendWsMessage({ type: 'set_notepad_tab', index: idx });
        };
        notepadTabs.appendChild(btn);
      });
    } else if (notepadTabs) {
      Array.from(notepadTabs.children).forEach((b, bIdx) => {
        b.classList.toggle('active', bIdx === notepadData.activeTabIndex);
      });
    }

    renderNotepadContent(false);
  }

  function applyPdfZoomAndMode() {
    const pct = Math.round(pdfUiState.zoom * 100);
    if (pdfZoomDisplay) pdfZoomDisplay.innerText = `${pct}%`;
    if (notepadPdfStage) {
      notepadPdfStage.style.width = `${pct}%`;
      notepadPdfStage.style.height = `${pct}%`;
    }
    if (notepadPdfContainer) {
      notepadPdfContainer.classList.toggle('pdf-night-mode', pdfUiState.nightMode);
    }
    if (pdfNightBtn) pdfNightBtn.classList.toggle('active', pdfUiState.nightMode);
    if (pdfFloatNightBtn) pdfFloatNightBtn.classList.toggle('active', pdfUiState.nightMode);
    document.body.classList.toggle('chart-fullscreen', pdfUiState.fullscreen);
    if (pdfExpandBtn) pdfExpandBtn.classList.toggle('active', pdfUiState.fullscreen);
    if (pdfFloatingBar) pdfFloatingBar.style.display = pdfUiState.fullscreen ? 'flex' : 'none';
  }

  function renderNotepadContent(forceSyncTextarea = false) {
    const tabs = notepadData.tabs || [];
    const activeTab = tabs[notepadData.activeTabIndex];
    const content = activeTab ? activeTab.content : '';
    const fontSize = notepadData.fontSize || 22;
    const hasPdf = Boolean(activeTab && activeTab.hasPdf);
    const showPdf = hasPdf && pdfUiState.preferChart;

    if (notepadPdfControls) notepadPdfControls.style.display = hasPdf ? 'flex' : 'none';
    if (notepadTextControls) notepadTextControls.style.display = showPdf ? 'none' : 'flex';
    if (pdfModeToggleBtn) {
      pdfModeToggleBtn.innerText = showPdf ? t('hud:notes', 'NOTES') : t('hud:chart', 'CHART');
      pdfModeToggleBtn.classList.toggle('active', showPdf);
    }

    if (showPdf) {
      if (notepadLiveViewer) notepadLiveViewer.style.display = 'none';
      if (notepadTextarea) notepadTextarea.style.display = 'none';
      if (notepadFormatBar) notepadFormatBar.style.display = 'none';
      if (notepadPdfContainer) notepadPdfContainer.style.display = 'block';

      const tabIdx = notepadData.activeTabIndex || 0;
      const pdfKey = `${tabIdx}|${activeTab.pdfName || ''}|${activeTab.pdfVersion || ''}|${activeTab.pdfPage || 0}`;
      if (pdfKey !== pdfUiState.loadedKey) {
        pdfUiState.loadedKey = pdfKey;
        const pageNum = Math.max(1, (activeTab.pdfPage || 0) + 1);
        const tokenQ = authToken ? `&token=${encodeURIComponent(authToken)}` : '';
        const baseUrl = `/api/notepad/pdf?tab=${tabIdx}&v=${encodeURIComponent(activeTab.pdfVersion || '1')}${tokenQ}`;
        if (notepadPdfFrame) notepadPdfFrame.src = `${baseUrl}#page=${pageNum}&view=FitH&toolbar=0&navpanes=0`;
        if (pdfOpenNativeLink) pdfOpenNativeLink.href = baseUrl;
      }
      applyPdfZoomAndMode();
      return;
    }

    if (pdfUiState.fullscreen) {
      pdfUiState.fullscreen = false;
      applyPdfZoomAndMode();
    }
    if (notepadPdfContainer) notepadPdfContainer.style.display = 'none';

    if (fontSizeDisplay) fontSizeDisplay.innerText = `${fontSize}px`;
    if (monoToggleBtn) monoToggleBtn.innerText = notepadData.isMonospace ? t('hud:mono', 'MONO') : t('hud:sans', 'SANS');

    if (notepadData.isLiveLocked) {
      // Live View Mode (Default / Locked for gigging)
      if (notepadLiveViewer) {
        notepadLiveViewer.style.display = 'block';
        notepadLiveViewer.innerHTML = parseStageNotes(content) || ('<div style="color: var(--text-dim); font-size: 15px; padding: 10px;">' + escapeHtml(t('hud:noNotesEdit', 'No notes for this song. Tap EDIT to type chords, lyrics, or notes.')) + '</div>');
        notepadLiveViewer.style.fontSize = `${fontSize}px`;
        notepadLiveViewer.classList.toggle('monospace', Boolean(notepadData.isMonospace));
      }
      if (notepadTextarea) notepadTextarea.style.display = 'none';
      if (notepadFormatBar) notepadFormatBar.style.display = 'none';

      if (editLockBtn) {
        editLockBtn.innerText = t('hud:liveView', 'LIVE VIEW');
        editLockBtn.className = 'btn btn-tool active';
      }
    } else {
      // Edit Mode
      if (notepadLiveViewer) notepadLiveViewer.style.display = 'none';
      if (notepadTextarea) {
        notepadTextarea.style.display = 'block';
        if (forceSyncTextarea || document.activeElement !== notepadTextarea) {
          notepadTextarea.value = content;
        }
        notepadTextarea.style.fontSize = `${fontSize}px`;
        notepadTextarea.style.fontFamily = notepadData.isMonospace ? 'var(--font-family-mono)' : 'var(--font-family-ui)';
      }
      if (notepadFormatBar) notepadFormatBar.style.display = 'flex';

      if (editLockBtn) {
        editLockBtn.innerText = t('hud:editMode', 'EDIT MODE');
        editLockBtn.className = 'btn btn-tool';
      }
    }
  }

  // --- Mixer Handling ---
  function bindTrackPointerHandlers(track) {
    if (!track || track.dataset.bound === '1') return;
    track.dataset.bound = '1';

    const faderType = track.getAttribute('data-fader');
    const slotIdx = track.getAttribute('data-slot');
    const channelType = track.getAttribute('data-type');
    const dragKey = faderType ? faderType : `slot:${slotIdx}:${channelType}`;

    const handlePointer = (e) => {
      const rect = track.getBoundingClientRect();
      if (rect.height <= 0) return;
      const clientY = e.touches ? e.touches[0].clientY : e.clientY;
      const normalized = 1.0 - Math.max(0, Math.min(1, (clientY - rect.top) / rect.height));

      if (faderType) {
        sendWsMessage({ type: 'set_fader', fader: faderType, value: normalized });
        if (faderType === 'masterFoh' && masterFohFill && masterFohHandle && masterFohVal) {
          masterFohFill.style.height = `${normalized * 100}%`;
          masterFohHandle.style.bottom = `${normalized * 100}%`;
          masterFohVal.innerText = normalized.toFixed(2);
        } else if (faderType === 'masterIem' && masterIemFill && masterIemHandle && masterIemVal) {
          masterIemFill.style.height = `${normalized * 100}%`;
          masterIemHandle.style.bottom = `${normalized * 100}%`;
          masterIemVal.innerText = normalized.toFixed(2);
        }
      } else if (slotIdx !== null) {
        sendWsMessage({ type: 'set_slot_fader', slot: parseInt(slotIdx), channel: channelType, value: normalized });
        const fill = track.querySelector('.fader-fill');
        const handle = track.querySelector('.fader-handle');
        const valLabel = track.parentElement.querySelector('.fader-val');
        if (fill) fill.style.height = `${normalized * 100}%`;
        if (handle) handle.style.bottom = `${normalized * 100}%`;
        if (valLabel) valLabel.innerText = (channelType === 'iem') ? `${(normalized * 2.0).toFixed(2)}x` : normalized.toFixed(2);
      }
    };

    const endDrag = () => {
      if (activeDragKey === dragKey) activeDragKey = null;
      track.onpointermove = null;
      track.onpointerup = null;
      track.onpointercancel = null;
    };

    track.onpointerdown = (e) => {
      activeDragKey = dragKey;
      try { track.setPointerCapture(e.pointerId); } catch (_) {}
      handlePointer(e);
      track.onpointermove = handlePointer;
      track.onpointerup = endDrag;
      track.onpointercancel = endDrag;
    };
  }

  function updateMixer(data) {
    if (!data) return;
    mixerData = { ...mixerData, ...data };

    if (activeDragKey !== 'masterFoh' && data.masterFoh !== undefined && masterFohFill && masterFohHandle && masterFohVal) {
      masterFohFill.style.height = `${data.masterFoh * 100}%`;
      masterFohHandle.style.bottom = `${data.masterFoh * 100}%`;
      masterFohVal.innerText = Number(data.masterFoh).toFixed(2);
    }
    if (activeDragKey !== 'masterIem' && data.masterIem !== undefined && masterIemFill && masterIemHandle && masterIemVal) {
      masterIemFill.style.height = `${data.masterIem * 100}%`;
      masterIemHandle.style.bottom = `${data.masterIem * 100}%`;
      masterIemVal.innerText = Number(data.masterIem).toFixed(2);
    }

    if (mixerStrips) {
      const slots = mixerData.slots || [];
      const existingStrips = mixerStrips.querySelectorAll('.channel-strip');
      const canPatchInPlace = !forceMixerRebuild && existingStrips.length === slots.length &&
        slots.every((s, idx) => existingStrips[idx].dataset.slotIndex === String(s.index));

      if (!canPatchInPlace) {
        if (activeDragKey && activeDragKey.startsWith('slot:'))
          return; // never tear down DOM under an active touch drag

        mixerStrips.innerHTML = '';
        slots.forEach((slot) => {
          const strip = document.createElement('div');
          strip.className = 'channel-strip';
          strip.dataset.slotIndex = String(slot.index);
          const safeSlotName = escapeHtml(slot.name);
          const fohNorm = (slot.fohLevel !== undefined) ? slot.fohLevel : 0.8;
          const iemOffsetVal = (slot.iemOffset !== undefined)
            ? Number(slot.iemOffset)
            : ((slot.iemLevel !== undefined) ? Number(slot.iemLevel) * 2.0 : 1.0);
          const iemNorm = Math.max(0, Math.min(1, iemOffsetVal * 0.5));
          strip.innerHTML = `
            <span class="strip-name" title="${safeSlotName}">${safeSlotName}</span>
            <div class="strip-faders-area">
              <div class="fader-column">
                <span class="fader-name">${escapeHtml(t('hud:foh', 'FOH'))}</span>
                <div class="touch-fader-track" data-slot="${slot.index}" data-type="foh">
                  <div class="fader-fill" style="height: ${fohNorm * 100}%;"></div>
                  <div class="fader-handle" style="bottom: ${fohNorm * 100}%;"></div>
                </div>
                <span class="fader-val">${Number(fohNorm).toFixed(2)}</span>
              </div>
              <div class="fader-column">
                <span class="fader-name">${escapeHtml(t('hud:iem', 'IEM'))}</span>
                <div class="touch-fader-track" data-slot="${slot.index}" data-type="iem">
                  <div class="fader-fill" style="height: ${iemNorm * 100}%;"></div>
                  <div class="fader-handle" style="bottom: ${iemNorm * 100}%;"></div>
                </div>
                <span class="fader-val">${iemOffsetVal.toFixed(2)}x</span>
              </div>
            </div>
            <div class="strip-btn-row">
              <button class="btn-mute ${!slot.fohEnabled ? 'muted' : ''}" data-slot="${slot.index}" data-type="foh">
                ${escapeHtml(t('hud:foh', 'FOH'))}
              </button>
              <button class="btn-mute ${!slot.iemEnabled ? 'muted' : ''}" data-slot="${slot.index}" data-type="iem">
                ${escapeHtml(t('hud:iem', 'IEM'))}
              </button>
            </div>
          `;
          mixerStrips.appendChild(strip);
        });
        forceMixerRebuild = false;
        setupFaderTouchListeners();
      } else {
        slots.forEach((slot, idx) => {
          const strip = existingStrips[idx];
          const nameEl = strip.querySelector('.strip-name');
          if (nameEl && nameEl.innerText !== (slot.name || '')) {
            nameEl.innerText = slot.name || '';
            nameEl.title = slot.name || '';
          }
          const fohNorm = (slot.fohLevel !== undefined) ? slot.fohLevel : 0.8;
          const iemOffsetVal = (slot.iemOffset !== undefined)
            ? Number(slot.iemOffset)
            : ((slot.iemLevel !== undefined) ? Number(slot.iemLevel) * 2.0 : 1.0);
          const iemNorm = Math.max(0, Math.min(1, iemOffsetVal * 0.5));

          if (activeDragKey !== `slot:${slot.index}:foh`) {
            const fohTrack = strip.querySelector('.touch-fader-track[data-type="foh"]');
            if (fohTrack) {
              const fill = fohTrack.querySelector('.fader-fill');
              const handle = fohTrack.querySelector('.fader-handle');
              const val = fohTrack.parentElement.querySelector('.fader-val');
              if (fill) fill.style.height = `${fohNorm * 100}%`;
              if (handle) handle.style.bottom = `${fohNorm * 100}%`;
              if (val) val.innerText = Number(fohNorm).toFixed(2);
            }
          }
          if (activeDragKey !== `slot:${slot.index}:iem`) {
            const iemTrack = strip.querySelector('.touch-fader-track[data-type="iem"]');
            if (iemTrack) {
              const fill = iemTrack.querySelector('.fader-fill');
              const handle = iemTrack.querySelector('.fader-handle');
              const val = iemTrack.parentElement.querySelector('.fader-val');
              if (fill) fill.style.height = `${iemNorm * 100}%`;
              if (handle) handle.style.bottom = `${iemNorm * 100}%`;
              if (val) val.innerText = `${iemOffsetVal.toFixed(2)}x`;
            }
          }
          const fohBtn = strip.querySelector('.btn-mute[data-type="foh"]');
          const iemBtn = strip.querySelector('.btn-mute[data-type="iem"]');
          if (fohBtn) fohBtn.classList.toggle('muted', !slot.fohEnabled);
          if (iemBtn) iemBtn.classList.toggle('muted', !slot.iemEnabled);
        });
      }
    }
  }

  function setupFaderTouchListeners() {
    document.querySelectorAll('.touch-fader-track').forEach(bindTrackPointerHandlers);

    document.querySelectorAll('.btn-mute').forEach((btn) => {
      btn.onclick = () => {
        const slotIdx = parseInt(btn.getAttribute('data-slot'));
        const type = btn.getAttribute('data-type');
        const isMuted = btn.classList.contains('muted');
        sendWsMessage({ type: 'set_slot_mute', slot: slotIdx, channel: type, enabled: isMuted });
        btn.classList.toggle('muted');
      };
    });
  }

  // --- Tab Navigation Setup ---
  function selectTab(viewId) {
    document.querySelectorAll('.tab-btn').forEach((b) => {
      b.classList.toggle('active', b.getAttribute('data-view') === viewId);
    });
    document.querySelectorAll('.view-pane').forEach((p) => {
      p.classList.toggle('active', p.id === viewId);
    });
  }

  document.querySelectorAll('.tab-btn').forEach((btn) => {
    btn.onclick = () => {
      const viewId = btn.getAttribute('data-view');
      selectTab(viewId);
    };
  });

  // Jump to Notepad Button on Stage HUD
  const jumpBtn = document.getElementById('jumpToNotepadBtn');
  if (jumpBtn) {
    jumpBtn.onclick = () => selectTab('notepadView');
  }

  // Fullscreen Button
  const fullscreenBtn = document.getElementById('fullscreenBtn');
  if (fullscreenBtn) {
    const syncFullscreenLabel = () => {
      fullscreenBtn.innerText = document.fullscreenElement ? t('hud:exitFull', 'EXIT FULL') : t('hud:fullscreen', 'FULLSCREEN');
    };
    syncFullscreenLabelFn = syncFullscreenLabel;
    document.addEventListener('fullscreenchange', syncFullscreenLabel);
    fullscreenBtn.onclick = () => {
      if (!document.fullscreenElement) {
        document.documentElement.requestFullscreen().then(syncFullscreenLabel).catch(err => console.warn(err));
      } else {
        document.exitFullscreen().then(syncFullscreenLabel).catch(err => console.warn(err));
      }
    };
  }

  // Song Sort Button
  if (songSortBtn) {
    songSortBtn.onclick = () => {
      if (sortMode === 'ALPHA') {
        sortMode = 'FAVORITES';
        songSortBtn.innerText = t('hud:sortFavFirst', 'SORT: FAV FIRST');
      } else if (sortMode === 'FAVORITES') {
        sortMode = 'CATEGORY';
        songSortBtn.innerText = t('hud:sortCategory', 'SORT: CATEGORY');
      } else {
        sortMode = 'ALPHA';
        songSortBtn.innerText = t('hud:sortAZ', 'SORT: A→Z');
      }
      renderSongsBubblesGrid();
    };
  }

  // Song Search Input
  if (songSearchInput) {
    songSearchInput.oninput = (e) => {
      searchFilterQuery = (e.target.value || '').trim().toLowerCase();
      renderSongsBubblesGrid();
    };
  }

  // Setlist Nav Buttons
  if (hudPrevBtn) hudPrevBtn.onclick = () => sendWsMessage({ type: 'prev_setlist' });
  if (hudNextBtn) hudNextBtn.onclick = () => sendWsMessage({ type: 'next_setlist' });

  // Panic Kill Button — guarded momentary: hold ~0.7s to fire (CSS fills the cap)
  const panicBtn = document.getElementById('panicBtn');
  if (panicBtn) {
    let panicHoldTimer = null;
    const PANIC_HOLD_MS = 700;
    const panicLabel = panicBtn.querySelector('.panic-label');

    const cancelPanicHold = () => {
      if (panicHoldTimer) { clearTimeout(panicHoldTimer); panicHoldTimer = null; }
      panicBtn.classList.remove('holding');
    };

    panicBtn.addEventListener('pointerdown', (e) => {
      e.preventDefault();
      cancelPanicHold();
      panicBtn.classList.add('holding');
      panicHoldTimer = setTimeout(() => {
        panicHoldTimer = null;
        panicBtn.classList.remove('holding');
        const sent = sendWsMessage({ type: 'panic' });
        if (!sent) {
          // Fallback to HTTP /api/panic if WS is mid-reconnect, and report honest status
          if (panicLabel) panicLabel.innerText = t('hud:panicSending', 'SENDING...');
          apiFetch('/api/panic', { method: 'POST' }).then((res) => {
            if (res.ok) panicBtn.classList.add('fired');
            if (panicLabel) panicLabel.innerText = res.ok ? t('hud:panicKilled', 'KILLED') : t('hud:panicOffline', 'OFFLINE');
          }).catch(() => {
            if (panicLabel) panicLabel.innerText = t('hud:panicOffline', 'OFFLINE');
          });
        } else {
          panicBtn.classList.add('fired');
          if (panicLabel) panicLabel.innerText = t('hud:panicKilled', 'KILLED');
        }
        if (navigator.vibrate) navigator.vibrate(90);
        setTimeout(() => {
          panicBtn.classList.remove('fired');
          if (panicLabel) panicLabel.innerText = t('hud:panicHold', 'PANIC \u00B7 HOLD');
        }, 1200);
      }, PANIC_HOLD_MS);
    });
    panicBtn.addEventListener('pointerup', cancelPanicHold);
    panicBtn.addEventListener('pointerleave', cancelPanicHold);
    panicBtn.addEventListener('pointercancel', cancelPanicHold);
  }

  // Dark / Bright front-panel theme toggle (persisted per tablet)
  const themeToggleBtn = document.getElementById('themeToggleBtn');
  function applyHudTheme(mode) {
    const cleanMode = (mode === 'bright') ? 'bright' : 'dark';
    document.documentElement.setAttribute('data-theme', cleanMode);
    if (themeToggleBtn) themeToggleBtn.innerText = (cleanMode === 'bright') ? t('hud:dark', 'DARK') : t('hud:bright', 'BRIGHT');
    const meta = document.querySelector('meta[name="theme-color"]');
    if (meta) meta.setAttribute('content', (cleanMode === 'bright') ? '#dddad2' : '#131619');
  }
  (function initHudTheme() {
    let saved = 'dark';
    try { saved = localStorage.getItem('fanfareHudTheme') || 'dark'; } catch (e) {}
    saved = (saved === 'bright') ? 'bright' : 'dark';
    applyHudTheme(saved);
  })();
  if (themeToggleBtn) {
    themeToggleBtn.onclick = () => {
      const next = (document.documentElement.getAttribute('data-theme') === 'bright') ? 'dark' : 'bright';
      applyHudTheme(next);
      try { localStorage.setItem('fanfareHudTheme', next); } catch (e) {}
    };
  }

  // Notepad Controls
  if (fontDecBtn) fontDecBtn.onclick = () => {
    notepadData.fontSize = Math.max(12, (notepadData.fontSize || 20) - 2);
    renderNotepadContent(false);
    sendWsMessage({ type: 'set_notepad_font_size', size: notepadData.fontSize });
  };
  if (fontIncBtn) fontIncBtn.onclick = () => {
    notepadData.fontSize = Math.min(48, (notepadData.fontSize || 20) + 2);
    renderNotepadContent(false);
    sendWsMessage({ type: 'set_notepad_font_size', size: notepadData.fontSize });
  };
  if (monoToggleBtn) monoToggleBtn.onclick = () => {
    notepadData.isMonospace = !notepadData.isMonospace;
    renderNotepadContent(false);
    sendWsMessage({ type: 'set_notepad_monospace', isMonospace: notepadData.isMonospace });
  };
  if (editLockBtn) editLockBtn.onclick = () => {
    notepadData.isLiveLocked = !notepadData.isLiveLocked;
    renderNotepadContent(true);
  };

  // Notepad PDF Chart Controls (Tablet Stage Mirror)
  const adjustPdfZoom = (delta) => {
    pdfUiState.zoom = Math.max(0.6, Math.min(2.6, Math.round((pdfUiState.zoom + delta) * 100) / 100));
    applyPdfZoomAndMode();
  };
  const resetPdfFit = () => {
    pdfUiState.zoom = 1.0;
    applyPdfZoomAndMode();
    if (notepadPdfContainer) {
      notepadPdfContainer.scrollTop = 0;
      notepadPdfContainer.scrollLeft = 0;
    }
  };
  const togglePdfNight = () => {
    pdfUiState.nightMode = !pdfUiState.nightMode;
    applyPdfZoomAndMode();
  };
  const togglePdfFullscreen = () => {
    pdfUiState.fullscreen = !pdfUiState.fullscreen;
    applyPdfZoomAndMode();
  };

  if (pdfModeToggleBtn) pdfModeToggleBtn.onclick = () => {
    pdfUiState.preferChart = !pdfUiState.preferChart;
    renderNotepadContent(false);
  };
  if (pdfZoomOutBtn) pdfZoomOutBtn.onclick = () => adjustPdfZoom(-0.2);
  if (pdfZoomInBtn) pdfZoomInBtn.onclick = () => adjustPdfZoom(0.2);
  if (pdfFitBtn) pdfFitBtn.onclick = resetPdfFit;
  if (pdfNightBtn) pdfNightBtn.onclick = togglePdfNight;
  if (pdfExpandBtn) pdfExpandBtn.onclick = togglePdfFullscreen;
  if (pdfFloatOutBtn) pdfFloatOutBtn.onclick = () => adjustPdfZoom(-0.2);
  if (pdfFloatFitBtn) pdfFloatFitBtn.onclick = resetPdfFit;
  if (pdfFloatInBtn) pdfFloatInBtn.onclick = () => adjustPdfZoom(0.2);
  if (pdfFloatNightBtn) pdfFloatNightBtn.onclick = togglePdfNight;
  if (pdfFloatExitBtn) pdfFloatExitBtn.onclick = togglePdfFullscreen;

  window.addEventListener('orientationchange', () => {
    if (pdfUiState.zoom <= 1.01) setTimeout(resetPdfFit, 150);
  });
  if (notepadTextarea) notepadTextarea.oninput = () => {
    const tabs = notepadData.tabs || [];
    if (tabs[notepadData.activeTabIndex]) {
      tabs[notepadData.activeTabIndex].content = notepadTextarea.value;
      sendWsMessage({ type: 'update_notepad_content', index: notepadData.activeTabIndex, content: notepadTextarea.value });
    }
  };

  // Notepad Format Toolbar Buttons
  document.querySelectorAll('.btn-fmt').forEach(btn => {
    btn.onclick = () => {
      const tag = btn.getAttribute('data-tag');
      if (!notepadTextarea) return;
      const start = notepadTextarea.selectionStart || 0;
      const end = notepadTextarea.selectionEnd || 0;
      const val = notepadTextarea.value || '';
      const selected = val.substring(start, end);

      let openTag = `[${tag}]`;
      let closeTag = `[/${tag}]`;
      let defaultText = selected || 'text';

      if (tag === 'bold') {
        openTag = '**';
        closeTag = '**';
        defaultText = selected || 'bold text';
      } else if (tag === 'chord') {
        openTag = '[';
        closeTag = ']';
        defaultText = selected || 'C#m7';
      }

      const replacement = openTag + defaultText + closeTag;
      notepadTextarea.value = val.substring(0, start) + replacement + val.substring(end);
      notepadTextarea.focus();
      notepadTextarea.selectionStart = start + openTag.length;
      notepadTextarea.selectionEnd = start + openTag.length + defaultText.length;
      
      const tabs = notepadData.tabs || [];
      if (tabs[notepadData.activeTabIndex]) {
        tabs[notepadData.activeTabIndex].content = notepadTextarea.value;
        sendWsMessage({ type: 'update_notepad_content', index: notepadData.activeTabIndex, content: notepadTextarea.value });
      }
    };
  });

  // --- DJ / Break Music Player ---
  const djBanksBar = document.getElementById('djBanksBar');
  const djDeckBadge = document.getElementById('djDeckBadge');
  const djXfadeBadge = document.getElementById('djXfadeBadge');
  const djAutoDjBadge = document.getElementById('djAutoDjBadge');
  const djTrackTitle = document.getElementById('djTrackTitle');
  const djTimeCurrent = document.getElementById('djTimeCurrent');
  const djTimeTotal = document.getElementById('djTimeTotal');
  const djProgressFill = document.getElementById('djProgressFill');
  const djPrevBtn = document.getElementById('djPrevBtn');
  const djPlayPauseBtn = document.getElementById('djPlayPauseBtn');
  const djNextBtn = document.getElementById('djNextBtn');
  const djTrackCount = document.getElementById('djTrackCount');
  const djPlaylistList = document.getElementById('djPlaylistList');

  const djYtUrlInput = document.getElementById('djYtUrlInput');
  const djYtGrabBtn = document.getElementById('djYtGrabBtn');
  const djYtGrabPlayBtn = document.getElementById('djYtGrabPlayBtn');
  const djYtStatusMsg = document.getElementById('djYtStatusMsg');

  let currentMp3State = null;

  function triggerYtDownload(playNow) {
    if (!djYtUrlInput) return;
    const url = djYtUrlInput.value.trim();
    if (!url) return;
    if (djYtStatusMsg) {
      djYtStatusMsg.style.display = 'block';
      djYtStatusMsg.innerText = t('hud:ytSending', 'Sending download request (MP3 192k) to Fanfare...');
    }
    apiFetch('/api/mp3/download', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ url: url, playNow: playNow })
    }).then(res => res.json()).then(data => {
      if (data.ok) {
        djYtUrlInput.value = '';
      } else if (djYtStatusMsg) {
        djYtStatusMsg.innerText = t('hud:ytErrorPrefix', 'Error:') + ' ' + (data.error || 'Failed');
      }
    }).catch(err => {
      if (djYtStatusMsg) djYtStatusMsg.innerText = t('hud:ytNetworkError', 'Network error:') + ' ' + err;
    });
  }

  if (djYtGrabBtn) djYtGrabBtn.onclick = () => triggerYtDownload(false);
  if (djYtGrabPlayBtn) djYtGrabPlayBtn.onclick = () => triggerYtDownload(true);

  async function fetchMp3Status() {
    try {
      const res = await apiFetch('/api/mp3');
      if (res.ok) {
        const data = await res.json();
        updateMp3Player(data);
      }
    } catch (e) {}
  }

  function updateMp3Player(data) {
    if (!data || !data.available) return;
    currentMp3State = data;

    // 1. Preset Banks
    if (djBanksBar && data.banks) {
      djBanksBar.innerHTML = '';
      data.banks.forEach((b) => {
        const btn = document.createElement('button');
        btn.className = `btn-dj-bank ${b.index === data.activeBank ? 'active' : ''}`;
        btn.innerText = `${b.index + 1}: ${b.name}`;
        btn.onclick = () => {
          apiFetch('/api/mp3/bank', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ index: b.index })
          });
        };
        djBanksBar.appendChild(btn);
      });
    }

    // 2. Deck status & Title
    if (djDeckBadge) {
      djDeckBadge.innerText = data.activeDeck === 0 ? t('hud:deckA', 'DECK A (LIVE)') : t('hud:deckB', 'DECK B (LIVE)');
    }
    if (djXfadeBadge) {
      djXfadeBadge.style.display = data.isCrossfading ? 'inline-block' : 'none';
    }
    if (djAutoDjBadge) {
      djAutoDjBadge.innerText = data.autoDj ? t('hud:autoDjOn', 'AUTO-DJ: ON') : t('hud:autoDjOff', 'AUTO-DJ: OFF');
    }
    if (djTrackTitle) {
      djTrackTitle.innerText = data.currentTitle || t('hud:noTrackLoaded', 'No track loaded');
    }

    // 3. Time & Progress
    const pos = Math.floor(data.position || 0);
    const len = Math.floor(data.length || 0);
    const posM = Math.floor(pos / 60);
    const posS = pos % 60;
    const lenM = Math.floor(len / 60);
    const lenS = len % 60;
    if (djTimeCurrent) djTimeCurrent.innerText = `${String(posM).padStart(2, '0')}:${String(posS).padStart(2, '0')}`;
    if (djTimeTotal) djTimeTotal.innerText = `${String(lenM).padStart(2, '0')}:${String(lenS).padStart(2, '0')}`;
    if (djProgressFill) {
      djProgressFill.style.width = (len > 0)
        ? `${Math.min(100, (pos / len) * 100)}%`
        : '0%';
    }

    // 4. Play / Pause Button
    if (djPlayPauseBtn) {
      djPlayPauseBtn.innerHTML = data.isPlaying ? ('&#10074;&#10074; ' + escapeHtml(t('hud:pause', 'PAUSE'))) : ('&#9658; ' + escapeHtml(t('hud:play', 'PLAY')));
      djPlayPauseBtn.onclick = () => {
        apiFetch(data.isPlaying ? '/api/mp3/pause' : '/api/mp3/play', { method: 'POST' });
      };
    }

    if (djPrevBtn) {
      djPrevBtn.onclick = () => {
        apiFetch('/api/mp3/prev', { method: 'POST' });
      };
    }

    if (djNextBtn) {
      djNextBtn.onclick = () => {
        apiFetch('/api/mp3/next', { method: 'POST' });
      };
    }

    // 5. Playlist Tracks
    if (djTrackCount) {
      djTrackCount.innerText = tf('hud:tracksCountFormat', '{count} Tracks', { count: (data.tracks || []).length });
    }
    if (djPlaylistList && data.tracks) {
      djPlaylistList.innerHTML = '';
      data.tracks.forEach((t) => {
        const row = document.createElement('div');
        const isPlaying = (t.index === data.currentTrackIndex);
        row.className = `dj-track-row ${isPlaying ? 'playing' : ''}`;
        
        const mins = Math.floor(t.duration / 60);
        const secs = Math.floor(t.duration % 60);
        const durStr = `${String(mins).padStart(2, '0')}:${String(secs).padStart(2, '0')}`;

        row.innerHTML = `
          <span class="dj-track-name">${isPlaying ? '&#9658; ' : ''}${t.index + 1}. ${escapeHtml(t.title)}</span>
          <span class="dj-track-duration">${durStr}</span>
        `;
        row.onclick = () => {
          apiFetch('/api/mp3/track', {
            method: 'POST',
            headers: { 'Content-Type': 'application/json' },
            body: JSON.stringify({ index: t.index })
          });
        };
        djPlaylistList.appendChild(row);
      });
    }
  }

  // --- Screen Wake Lock API ---
  async function requestWakeLock() {
    if ('wakeLock' in navigator && wakeLockPill) {
      try {
        const lock = await navigator.wakeLock.request('screen');
        wakeLockPill.innerText = t('hud:screenAwake', 'SCREEN AWAKE');
        wakeLockPill.style.color = 'var(--accent-green-bright)';
        lock.addEventListener('release', () => {
          wakeLockPill.innerText = t('hud:screenSleep', 'SCREEN SLEEP');
          wakeLockPill.style.color = 'var(--text-dim)';
        });
      } catch (err) {
        console.warn('Wake Lock request failed:', err);
      }
    }
  }

  // --- Stage Clock ---
  function updateClock() {
    if (clockDisplay) {
      const now = new Date();
      clockDisplay.innerText = now.toTimeString().split(' ')[0];
    }
  }
  setInterval(updateClock, 1000);
  updateClock();

  window.addEventListener('DOMContentLoaded', () => {
    connectWebSocket();
    requestWakeLock();
    fetchI18n();
  });
})();
