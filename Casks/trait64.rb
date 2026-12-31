# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.16.0"
  sha256 arm:   "14a077da48df8070ba82e3b4da36c51a065d03fab187e07fdee469c841aeaa19",
         intel: "d651038777ecefe36b8f0e8547508a281d5da11591c17c9b7b2e1d7b646d2a3e"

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
