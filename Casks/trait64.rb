# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.17.0"
  sha256 arm:   "bb2f72a7c13d2c5c364d6acefcb288ccdddc2fab7e599b78ce42bd80277682f0",
         intel: "db55f4336a39fe5c8ac8158b8c6bfc8ea5eddb118a139ce4f96a82192408dc3b"

  url "https://github.com/SimzyGit/Trait64/releases/download/v#{version}/Trait64-#{version}-macos-#{arch}.dmg"
  name "Trait64"
  desc "Free chess database, analysis and training"
  homepage "https://github.com/SimzyGit/Trait64"

  app "trait64.app"

  caveats <<~EOS
    Trait64 is not signed with an Apple certificate: the first time, right-click
    the application and choose Open.
  EOS
end
