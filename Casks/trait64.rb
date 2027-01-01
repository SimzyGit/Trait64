# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.19.0"
  sha256 arm:   "4b6c0b21c1a8dc6e4246de80fd6be6ae725fd50ec30ac3ad967290963aea0fb8",
         intel: "c9645d8d078ea47cca3ace57b6a74e453885899bb55ed0c06401d7f008e040e5"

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
