# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.15.0"
  sha256 arm:   "b9b4b66fa94a62eb07d19c1be519aa07fa20e4262cbb45d83e4821fe942d9054",
         intel: "ffffc8d2ed66f9fc58964d4dd17fc600744dd239716095bcd8f34fe3eb8554cd"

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
