(function () {
  /* 1. Menu mobile acessivel */
  var btn = document.getElementById("nav-toggle");
  var menu = document.getElementById("nav-links");
  if (btn && menu) {
    btn.addEventListener("click", function () {
      var open = menu.classList.toggle("open");
      btn.setAttribute("aria-expanded", open ? "true" : "false");
    });
  }

  /* 2. Troca de visualizacao no Showcase da Home */
  var tabs = document.querySelectorAll(".tab-btn[data-img]");
  var heroImg = document.getElementById("showcase-img");
  var heroCap = document.getElementById("showcase-cap");
  if (tabs.length && heroImg && heroCap) {
    tabs.forEach(function (tab) {
      tab.addEventListener("click", function () {
        tabs.forEach(function (t) { t.setAttribute("aria-selected", "false"); });
        tab.setAttribute("aria-selected", "true");
        heroImg.src = tab.getAttribute("data-img");
        heroImg.alt = tab.getAttribute("data-alt") || "";
        heroCap.textContent = tab.getAttribute("data-cap") || "";
      });
    });
  }

  /* 3. Seletor de paleta real dos temas do PS2 HUB */
  var themePills = document.querySelectorAll(".theme-pill[data-accent]");
  if (themePills.length) {
    themePills.forEach(function (pill) {
      pill.addEventListener("click", function () {
        themePills.forEach(function (p) { p.classList.remove("active"); });
        pill.classList.add("active");
        var acc = pill.getAttribute("data-accent");
        var cya = pill.getAttribute("data-cyan") || acc;
        document.documentElement.style.setProperty("--accent", acc);
        document.documentElement.style.setProperty("--cyan", cya);
      });
    });
  }

  /* 4. Lightbox para capturas de tela */
  var lb = document.getElementById("lightbox");
  var lbImg = document.getElementById("lightbox-img");
  var lbCap = document.getElementById("lightbox-cap");
  var lbClose = document.getElementById("lightbox-close");
  var lastTrigger = null;

  function closeLb() {
    if (!lb) return;
    lb.classList.remove("open");
    if (lastTrigger) lastTrigger.focus();
  }

  if (lb && lbImg && lbCap && lbClose) {
    document.querySelectorAll("figure img, #showcase-img").forEach(function (img) {
      img.addEventListener("click", function () {
        lastTrigger = img;
        lbImg.src = img.src;
        lbImg.alt = img.alt;
        var fig = img.closest("figure");
        lbCap.textContent = fig && fig.querySelector("figcaption")
          ? fig.querySelector("figcaption").textContent
          : (heroCap ? heroCap.textContent : img.alt);
        lb.classList.add("open");
        lbClose.focus();
      });
    });
    lbClose.addEventListener("click", closeLb);
    lb.addEventListener("click", function (ev) {
      if (ev.target === lb) closeLb();
    });
  }

  document.addEventListener("keydown", function (ev) {
    if (ev.key === "Escape") {
      if (lb && lb.classList.contains("open")) {
        closeLb();
      } else if (menu && menu.classList.contains("open") && btn) {
        menu.classList.remove("open");
        btn.setAttribute("aria-expanded", "false");
        btn.focus();
      }
    }
  });

  /* 5. Botao Copiar em blocos de codigo */
  document.querySelectorAll("pre").forEach(function (pre) {
    if (!navigator.clipboard) return;
    var wrap = document.createElement("div");
    wrap.className = "code-wrap";
    pre.parentNode.insertBefore(wrap, pre);
    wrap.appendChild(pre);

    var copyBtn = document.createElement("button");
    copyBtn.type = "button";
    copyBtn.className = "copy-btn";
    copyBtn.textContent = "Copiar";
    copyBtn.addEventListener("click", function () {
      var code = pre.querySelector("code");
      navigator.clipboard.writeText(code ? code.textContent : pre.textContent).then(function () {
        copyBtn.textContent = "Copiado!";
        setTimeout(function () { copyBtn.textContent = "Copiar"; }, 1600);
      });
    });
    wrap.appendChild(copyBtn);
  });
})();
