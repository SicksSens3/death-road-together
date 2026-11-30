# Called on the disposable cache after the feature selections and online scripts are in place.
function Online-WriteFeatureSettings([string]$Game) {
    $mods=Join-Path $Game 'deathforth/mods'
    $features=Join-Path $mods 'features'
    $manifests=@{}
    if(Test-Path -LiteralPath $features){
        foreach($file in Get-ChildItem -LiteralPath $features -File -Filter '*.online.json'){
            $id=$file.Name.Substring(0,$file.Name.Length-12)
            if(!(Test-Path -LiteralPath (Join-Path $features ($id+'.df')) -PathType Leaf)){continue}
            if($id -cnotmatch '^[a-z][a-z0-9-]{0,39}\z' -or $file.Length -gt 32768){throw "Invalid feature declaration $($file.Name)"}
            $manifests[$id]=[IO.File]::ReadAllText($file.FullName) | ConvertFrom-Json
        }
    }
    $lines=[Collections.Generic.List[string]]::new()
    $lines.Add('')
    $ids=[string[]]@($manifests.Keys)
    [Array]::Sort($ids,[StringComparer]::Ordinal)
    $getters=@();$bounds=@();$pages=@();$bindings=@{};$localWords=@{}
    foreach($id in $ids){
        $m=$manifests[$id]
        if($m.version -ne 1 -or $m.title -isnot [string] -or $m.title -cnotmatch '^[A-Za-z0-9][A-Za-z0-9 &/(),.-]{0,47}\z' -or
           $m.settings -isnot [array] -or !$m.settings.Count){throw "Invalid online settings header for $id"}
        $labels=@{}
        for($j=0;$j -lt $m.settings.Count;$j++){
            $s=$m.settings[$j];$n=$getters.Count
            if($n -ge 16){throw 'Online settings exceed the 16 registered gameplay values supported by this protocol.'}
            if($s.label -isnot [string] -or $s.label -cnotmatch '^[A-Za-z0-9][A-Za-z0-9 &/(),.-]{0,39}\z' -or
               $labels.ContainsKey($s.label)){throw "Invalid or duplicate setting label for $id"}
            $labels[$s.label]=1
            foreach($word in @($s.get,$s.set)){
                if($word -isnot [string] -or $word -cnotmatch '^dr-[a-z0-9][a-z0-9-]{0,39}\z'){throw "Invalid setting word for $id"}
            }
            $localWords[$s.get]=1;$localWords[$s.set]=1
            if($s.type -ceq 'boolean'){$lo=0;$hi=1}
            elseif($s.type -ceq 'integer' -and ($s.min -is [int] -or $s.min -is [long]) -and
                   ($s.max -is [int] -or $s.max -is [long]) -and $s.min -ge -32768 -and $s.max -le 32767 -and $s.min -lt $s.max){
                $lo=$s.min;$hi=$s.max
            }else{throw "Invalid type or integer bounds for $id setting $($s.label)"}
            if($j%5 -eq 0){$pages+=@(@{title=$m.title;rows=[Collections.Generic.List[string]]::new()})}
            $getters+=$s.get;$bounds+="$lo $hi"
            $lines.Add(": dr-fs-read-$n dr-feature-remote? if $n 51 dr-party-action else $($s.get) $lo $hi clamp then ;")
            if($null -ne $s.effective){
                if($s.effective -isnot [string] -or $s.effective -cnotmatch '^dr-[a-z0-9][a-z0-9-]{0,39}\z' -or
                   $s.effective -in @($s.get,$s.set) -or $bindings.ContainsKey($s.effective)){throw "Invalid effective binding for $id"}
                $bindings[$s.effective]=1
                $lines.Add("' dr-fs-read-$n to $($s.effective)")
            }
            $format=if($s.type -ceq 'boolean'){' dr-onoff'}else{''}
            $lines.Add((': dr-fs-label-{0} ($ "{1}: " .. dr-fs-read-{0}{2} $) ;' -f $n,$s.label,$format))
            if($s.type -ceq 'boolean'){
                $lines.Add(": dr-fs-edit-$n dr-feature-editable if 1 dr-fs-read-$n - $($s.set) then dr-feature-screen ;")
            }else{
                $lines.Add("defer dr-fs-edit-$n")
                $lines.Add(": dr-fs-less-$n dr-feature-editable if dr-fs-read-$n 1- $lo max $($s.set) then dr-fs-edit-$n ;")
                $lines.Add(": dr-fs-more-$n dr-feature-editable if dr-fs-read-$n 1+ $hi min $($s.set) then dr-fs-edit-$n ;")
                $lines.Add((': dr-fs-detail-{0} dr-panel "FEATURE SETTINGS" cyoa-title! dr-fs-label-{0} text!' -f $n))
                $lines.Add((' choice( "DECREASE" )choice: dr-fs-less-{0} choice( "INCREASE" )choice: dr-fs-more-{0}' -f $n))
                $lines.Add((' choice( "BACK" )choice: dr-feature-screen back-esc ; last to dr-fs-edit-{0}' -f $n))
            }
            $pages[-1].rows.Add(" choice( dr-fs-label-$n )choice: dr-fs-edit-$n")
        }
    }
    foreach($word in $bindings.Keys){if($localWords.ContainsKey($word)){throw "Effective binding overlaps a local getter or setter: $word"}}
    $lines.Add(": dr-fs-bounds $($bounds -join ' ') $($getters.Count) ;")
    $lines.Add(": dr-fs-snapshot $($getters -join ' ') ;")
    $lines.Add("$($pages.Count) to dr-feature-pages")
    $lines.Add(': dr-fs-list dr-panel "FEATURE SETTINGS" cyoa-title!')
    $lines.Add(' 0 10 dr-party-action 2 = 8 34 dr-party-action 0= and if "Waiting for host settings." text! dr-feature-navigation exit then')
    for($page=0;$page -lt $pages.Count;$page++){
        $lines.Add((' dr-feature-page {0} = if "{1}" text!' -f $page,$pages[$page].title))
        $lines.AddRange($pages[$page].rows)
        $lines.Add(' then')
    }
    $lines.Add(' dr-feature-navigation ; last to dr-feature-screen')
    [IO.File]::AppendAllText((Join-Path $mods 'party.df'),($lines -join [char]10)+[char]10,[Text.Encoding]::ASCII)
}
