var DJPico = {};

DJPico.init = function () {};
DJPico.shutdown = function () {};

// Toggle de play al presionar (valor > 0); ignora el soltar
DJPico.playButton = function (channel, control, value, status, group) {
  if (value > 0) {
    engine.setValue(group, "play", !engine.getValue(group, "play"));
  }
};

// Toggle de sync al presionar (valor > 0); ignora el soltar
DJPico.syncButton = function (channel, control, value, status, group) {
  if (value > 0) {
    engine.setValue(group, "sync_enabled", !engine.getValue(group, "sync_enabled"));
  }
};

// Encoder de navegación: gira = baja/sube de a una pista.
// Mantener apretado y girar = salto de 10 pistas.
DJPico.browseHeld = false;

DJPico.browseEncoder = function (channel, control, value, status, group) {
  var delta = (value < 64) ? value : value - 128;   // 1 = +1, 127 = -1
  var dir = (delta > 0) ? 1 : -1;
  var steps = Math.abs(delta) * (DJPico.browseHeld ? 10 : 1);
  for (var i = 0; i < steps; i++) {
    engine.setValue("[Library]", "MoveVertical", dir);
  }
};

DJPico.browsePush = function (channel, control, value, status, group) {
  DJPico.browseHeld = (value > 0);
};