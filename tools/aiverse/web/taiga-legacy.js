// Web shell plugin of the AIVERSE build: hands the three.js version's save (localStorage "taiga.dynasty.1", written
// by docs/dynasty.js on the same origin) to the game once. ui/main.lua calls read(); scripts/view/camp.lua sends
// the camp, expeditions and skills into the match as legacy_chunk / legacy_end commands; done() marks the import.
// Inserted into the staged index.html by tools/aiverse/build-web.sh.
(function () {
  var KEY = 'taiga.dynasty.1', MARK = 'taiga.dynasty.1.aiverse';
  var R = window.AiversePlugins = window.AiversePlugins || {};
  R.plugins = R.plugins || {};
  var register = R.register || function (name, impl) { R.plugins[name] = impl; };
  register('taiga-legacy', {
    read: function () {
      try {
        if (localStorage.getItem(MARK)) return null;
        var snap = JSON.parse(localStorage.getItem(KEY) || 'null');
        var life = snap && snap.life;
        if (!life) return null;
        return {text: JSON.stringify({settlement: life.settlement || null, atlas: life.atlas || null,
                                      practice: life.practice || null, winters: life.winters || 0})};
      } catch (e) { return null; }
    },
    done: function () {
      try { localStorage.setItem(MARK, String(Date.now())); } catch (e) {}
      return true;
    }
  });
})();
