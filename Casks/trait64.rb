# Le dépôt sert lui-même de « tap » : voir docs/STORES.md.
cask "trait64" do
  arch arm: "arm64", intel: "x86_64"

  version "1.18.0"
  sha256 arm:   "fc49d1e2ddfbf7afed8e90fb645384615d3cc58b479364acb1c6590643c99377",
         intel: "4e05a4ac80ff52c30bf2de4e9149fd67c42ee5bbcde4212b74614b2f9ef22e81"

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
