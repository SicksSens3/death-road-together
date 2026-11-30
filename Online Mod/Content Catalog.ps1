# Build an allowlist from the installed, local sprite sheets. Never reads a peer path.
function Online-WriteContentCatalog([string]$Game) {
    Add-Type -AssemblyName System.Drawing
    $bytes=[byte[]]::new(552)
    [Text.Encoding]::ASCII.GetBytes('DRAC0002').CopyTo($bytes,0)
    $parts=@('heads','hair','hats','glasses','beards','bodies','bodies')
    for($gender=0;$gender -lt 2;$gender++){
        $prefix=if($gender){'female'}else{'male'}
        for($part=0;$part -lt 7;$part++){
            # UVULA only loads a male beard atlas. Do not invent a range from
            # an unrelated file merely placed next to the installed sheets.
            if($gender -eq 1 -and $part -eq 4){continue}
            $count=0;$frames=if($part -ge 5){20}else{2}
            foreach($extra in @('','_extra')){
                $path=Online-Child $Game ('gfx/chars/dr2c_'+$prefix+'_'+$parts[$part]+$extra+'.png')
                if(-not(Test-Path -LiteralPath $path)){
                    if(-not $extra){throw 'A required base character sprite sheet is missing.'}
                    continue
                }
                $image=[Drawing.Bitmap]::new($path)
                try{
                    $area=[long]$image.Width*$image.Height
                    if($image.Width%24 -or $image.Height%24 -or $area%(24*24*$frames)){
                        throw 'Unsupported installed character sprite sheet dimensions.'
                    }
                    $count+=[int]($area/(24*24*$frames))
                }finally{$image.Dispose()}
            }
            $max=if($part -eq 0 -or $part -ge 5){256}else{255}
            if($count -gt $max -or (-not $count -and -not($gender -eq 1 -and $part -eq 4))){
                throw 'Installed character sprite count is outside the online protocol limits.'
            }
            [BitConverter]::GetBytes([uint16]$count).CopyTo($bytes,8+2*($gender*7+$part))
        }
    }
    for($palette=0;$palette -lt 2;$palette++){
        $name=if($palette){'hairpalette.png'}else{'skinpalette.png'}
        $image=[Drawing.Bitmap]::new((Online-Child $Game ('gfx/chars/'+$name)))
        try{
            if($image.Height -ne 1 -or $image.Width -gt 256){throw 'Unsupported installed character palette.'}
            [BitConverter]::GetBytes([uint16]$image.Width).CopyTo($bytes,36+2*$palette)
        }finally{$image.Dispose()}
    }
    $names=@('dr2c_special_chars.png','dr2c_special_chars48.png')
    for($mode=0;$mode -lt 2;$mode++){
        $size=24*($mode+1)
        $image=[Drawing.Bitmap]::new((Online-Child $Game ('gfx/chars/'+$names[$mode])))
        try{
            if($image.Width -ne 7*$size -or $image.Height%$size -or $image.Height/$size -gt 255){
                throw 'Unsupported installed rare sprite sheet dimensions.'
            }
            $rows=[int]($image.Height/$size)
            $starts=@(5,3,0);$ends=@(7,5,3)
            for($row=1;$row -le $rows;$row++){
                $mask=0
                for($layer=0;$layer -lt 3;$layer++){
                    $found=$false
                    for($y=($row-1)*$size;$y -lt $row*$size -and -not $found;$y++){
                        for($x=$starts[$layer]*$size;$x -lt $ends[$layer]*$size;$x++){
                            if($image.GetPixel($x,$y).A){$found=$true;break}
                        }
                    }
                    if($found){$mask=$mask -bor (1 -shl $layer)}
                }
                $bytes[40+$mode*256+$row]=[byte]$mask
            }
        }finally{$image.Dispose()}
    }
    [IO.File]::WriteAllBytes((Online-Child $Game 'online-content.dat'),$bytes)
}
