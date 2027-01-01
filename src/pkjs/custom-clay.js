// Hide the sound options on watches without a speaker, and keep the volume
// slider tied to the animation and sound switches (as in Logograph's settings).
module.exports = function () {
  var clayConfig = this;

  clayConfig.on(clayConfig.EVENTS.AFTER_BUILD, function () {
    var data = (clayConfig.meta && clayConfig.meta.userData) || {};
    var hasSpeaker = data.hasSpeaker !== false;
    var animate = clayConfig.getItemByMessageKey('ANIMATE');
    var sound = clayConfig.getItemByMessageKey('SFX_ENABLED');
    var volume = clayConfig.getItemByMessageKey('SFX_VOLUME');

    function sync() {
      var animateOn = animate ? !!animate.get() : true;
      var soundOn = sound ? !!sound.get() : true;
      if (sound) {
        if (hasSpeaker && animateOn) sound.show();
        else sound.hide();
      }
      if (volume) {
        if (hasSpeaker && animateOn && soundOn) volume.show();
        else volume.hide();
      }
    }

    if (animate) animate.on('change', sync);
    if (sound) sound.on('change', sync);
    sync();
  });
};
