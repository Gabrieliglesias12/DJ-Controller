var DJPico = {};

DJPico.init = function () {};
DJPico.shutdown = function () {};

// Toggle de play al presionar (valor > 0); ignora el soltar
DJPico.playButton = function (channel, control, value, status, group) {
  if (value > 0) {
    engine.setValue(group, "play", !engine.getValue(group, "play"));
  }
};