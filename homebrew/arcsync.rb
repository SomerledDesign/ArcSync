class Arcsync < Formula
  desc "Archive a Photos library to a hybrid CD/DVD ISO"
  homepage "https://github.com/SomerledDesign/ArcSync"
  url "https://github.com/SomerledDesign/ArcSync/archive/refs/tags/v1.2.0.tar.gz"
  sha256 "5a39a9468356fcb873d95c9a819cbef0653fbc1ede997cdcdd81e2971a5bac52"
  license "MIT"
  depends_on :macos

  def install
    system "make", "PREFIX=#{prefix}", "install"
  end

  test do
    assert_match "arcsync 1.2.0", shell_output("#{bin}/arcsync --version 2>&1")
    assert_path_exists man1/"arcsync.1"
  end
end
