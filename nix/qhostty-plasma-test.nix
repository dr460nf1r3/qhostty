# Starts Qhostty from the Plasma launcher in a new Wayland session.
{
  testers,
  qhostty,
  ncurses,
}:
testers.runNixOSTest {
  name = "qhostty-plasma";
  enableOCR = true;

  nodes.machine = {
    virtualisation = {
      memorySize = 4096;
      cores = 4;
    };
    services.desktopManager.plasma6.enable = true;
    services.displayManager = {
      sddm.enable = true;
      sddm.wayland.enable = true;
      defaultSession = "plasma";
      autoLogin = {
        enable = true;
        user = "alice";
      };
    };
    users.users.alice = {
      isNormalUser = true;
      uid = 1000;
    };
    environment.systemPackages = [qhostty ncurses];
  };

  testScript = ''
    machine.wait_until_succeeds("pgrep -u alice -f plasmashell", timeout=300)
    # The splash screen takes the keyboard.
    machine.wait_until_fails("pgrep -u alice -f ksplashqml", timeout=120)
    machine.sleep(5)

    with subtest("The launcher starts Qhostty"):
        # Plasma ignores the key while it still loads the panel.
        for _ in range(6):
            machine.send_key("esc")
            machine.sleep(1)
            machine.send_key("meta_l")
            machine.sleep(5)
            if "All Applications" in machine.get_screen_text():
                break
        else:
            raise Exception("The launcher did not open")
        machine.send_chars("qhostty", delay=0.1)
        machine.wait_for_text("Qhostty", timeout=60)
        machine.screenshot("launcher")
        machine.send_key("ret")
        machine.wait_until_succeeds("pgrep -u alice -f bin/.*qhostty", timeout=60)
        machine.sleep(10)

    with subtest("The shell has the Ghostty environment"):
        machine.send_chars("env > /tmp/environment\n")
        machine.wait_for_file("/tmp/environment", timeout=60)
        machine.succeed("grep -x TERM=xterm-ghostty /tmp/environment")
        machine.send_chars("infocmp > /tmp/terminfo\n")
        machine.wait_until_succeeds("grep xterm-ghostty /tmp/terminfo", timeout=30)
        machine.send_chars("declare -F > /tmp/functions\n")
        machine.wait_until_succeeds("grep __ghostty /tmp/functions", timeout=30)
        machine.screenshot("terminal")

    with subtest("The quick terminal opens and closes"):
        machine.send_chars("qhostty +toggle-quick-terminal; echo done > /tmp/quick\n")
        machine.wait_for_file("/tmp/quick", timeout=30)
        machine.sleep(3)
        machine.send_chars("tty > /tmp/quick-tty\n")
        machine.wait_for_file("/tmp/quick-tty", timeout=30)
        machine.screenshot("quick-terminal")
        machine.succeed("test $(pgrep -u alice -cx bash) -ge 2")
        machine.succeed("pgrep -u alice -f bin/.*qhostty")
  '';
}
