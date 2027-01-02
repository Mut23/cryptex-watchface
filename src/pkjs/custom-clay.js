// Keep the dependent settings in step with the watch's capabilities and with each other:
// no speaker or no animation -> no sound options; sound off -> no conditions;
// only the scheduled mode -> show the hour range; only the industrial plate -> etched digits;
// 3D off -> no edge shading. Follows Logograph's settings logic.
module.exports = function () {
  var clayConfig = this;

  clayConfig.on(clayConfig.EVENTS.AFTER_BUILD, function () {
    var data = (clayConfig.meta && clayConfig.meta.userData) || {};
    var hasSpeaker = data.hasSpeaker !== false;
    var animate = clayConfig.getItemByMessageKey('ANIMATE');
    var sound = clayConfig.getItemByMessageKey('SFX_ENABLED');
    var mode = clayConfig.getItemByMessageKey('SFX_MODE');
    var start = clayConfig.getItemByMessageKey('SFX_START_HOUR');
    var end = clayConfig.getItemByMessageKey('SFX_END_HOUR');
    var volume = clayConfig.getItemByMessageKey('SFX_VOLUME');
    var backdrop = clayConfig.getItemByMessageKey('BACKDROP');
    var etched = clayConfig.getItemByMessageKey('ETCHED');
    var fx3d = clayConfig.getItemByMessageKey('FX3D_MODE');
    var fxShadow = clayConfig.getItemByMessageKey('FX3D_SHADOW');

    function value(item) {
      var v = item ? item.get() : null;
      if (v && typeof v === 'object' && v.value !== undefined) v = v.value;
      return v;
    }

    function show(item, visible) {
      if (!item) return;
      if (visible) item.show();
      else item.hide();
    }

    function sync() {
      var animateOn = animate ? !!animate.get() : true;
      var soundOn = sound ? !!sound.get() : true;
      var withSound = hasSpeaker && animateOn && soundOn;
      var scheduled = withSound && parseInt(value(mode), 10) === 2;
      var industrial = backdrop ? parseInt(value(backdrop), 10) === 1 : true;
      var fxOn = fx3d ? parseInt(value(fx3d), 10) > 0 : false;

      show(etched, industrial);
      show(fxShadow, fxOn);
      show(sound, hasSpeaker && animateOn);
      show(mode, withSound);
      show(volume, withSound);
      show(start, scheduled);
      show(end, scheduled);
    }

    [animate, sound, mode, backdrop, fx3d].forEach(function (item) {
      if (item) item.on('change', sync);
    });
    sync();
  });
};
