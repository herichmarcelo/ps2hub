/* Troca a tela de exemplo e as cores da página pelo tema escolhido */
(function () {
  var tela = document.getElementById("tela");
  var botoes = document.querySelectorAll("[data-t]");
  botoes.forEach(function (b) {
    b.addEventListener("click", function () {
      botoes.forEach(function (o) { o.setAttribute("aria-pressed", String(o === b)); });
      document.documentElement.dataset.hub = b.dataset.t;
      tela.src = "img/inicio-" + b.dataset.t + ".webp";
    });
  });
})();
