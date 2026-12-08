const InputUIConfig = (() => {
  const directions = {
    left: 'translateX(-100%)',
    right: 'translateX(100%)',
    up: 'translateY(-100%)',
    down: 'translateY(100%)'
  };

  function number(value, fallback, min, max) {
    return Number.isFinite(value) ? Math.max(min, Math.min(max, value)) : fallback;
  }

  function color(value, fallback) {
    return typeof value === 'string' && CSS.supports('color', value) ? value : fallback;
  }

  async function load(kind) {
    let config = {};
    let integration = false;
    try {
      const response = await fetch('/config', { signal: AbortSignal.timeout(800) });
      if (response.ok) {
        const document = await response.json();
        config = document?.[kind] ?? {};
        integration = document?.['FlydigiOBSlink Integration'] === true;
      }
    } catch {
      // A missing or invalid config uses the built-in appearance.
    }
    const mouse = kind === 'mouse';
    const accent = color(config.accent, '#61e8dc');
    const glow = config.glow ?? {};
    const autoHide = config.autoHide ?? {};
    const scrollAnimation = config.scrollAnimation ?? {};
    const direction = Object.hasOwn(directions, autoHide.direction) ? autoHide.direction : mouse ? 'left' : 'down';
    return {
      integration,
      sensitivity: number(config.sensitivity, 1, 0, 20),
      scrollAnimation: {
        enabled: scrollAnimation.enabled !== false,
        durationMs: number(scrollAnimation.durationMs, 140, 1, 5000),
        minimumScale: number(scrollAnimation.minimumScale, 0.10, 0, 1)
      },
      accent,
      background: color(config.background, 'rgba(12, 20, 29, .76)'),
      glow: {
        enabled: glow.enabled !== false,
        color: color(glow.color, accent),
        opacity: number(glow.opacity, mouse ? 0.46 : 0.25, 0, 1),
        radius: number(glow.radius, mouse ? 230 : 22, 1, 1200),
        fadeMs: number(glow.fadeMs, mouse ? 145 : 140, 0, 10000)
      },
      autoHide: {
        enabled: autoHide.enabled === true,
        idleMs: number(autoHide.idleMs, 3000, 0, 3600000),
        slideMs: number(autoHide.slideMs, 280, 0, 10000),
        direction
      }
    };
  }

  function autoHide(element, settings, linkEnabled, device) {
    let timer;
    let hidden = false;
    let blocked = false;
    let offscreen = false;
    let lastActivity;
    element.style.transition = `transform ${settings.slideMs}ms ease-in-out`;

    function setHidden(value) {
      if (hidden === value) return;
      hidden = value;
      element.style.transform = hidden ? directions[settings.direction] : 'translate(0, 0)';
    }

    function update(active, link, cursorAllowed = true) {
      const connected = linkEnabled && link?.connected;
      const desktopActivity = connected && link.active === 'desktop' ? link[device + 'Activity'] || undefined : undefined;
      const shouldBlock = connected && link.active === 'controller';
      if (shouldBlock || !cursorAllowed) {
        clearTimeout(timer);
        timer = undefined;
        blocked ||= shouldBlock;
        offscreen ||= !cursorAllowed;
        lastActivity = desktopActivity;
        setHidden(true);
        return;
      }
      const ownActivity = desktopActivity !== undefined && desktopActivity !== lastActivity;
      if (offscreen && !active && !ownActivity) return;
      offscreen = false;
      if (blocked && connected && desktopActivity === undefined) return;
      active ||= blocked || ownActivity;
      blocked = false;
      lastActivity = desktopActivity;
      if (active) {
        clearTimeout(timer);
        timer = undefined;
        setHidden(false);
      } else if (settings.enabled && !hidden && timer === undefined) {
        timer = setTimeout(() => {
          timer = undefined;
          setHidden(true);
        }, settings.idleMs);
      }
    }

    update(false);
    return update;
  }

  return { load, autoHide };
})();
