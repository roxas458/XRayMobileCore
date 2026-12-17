function normal                (shader, t_base, t_second, t_detail)
  shader:begin                ("r1_tl","hud_scopes")
        : sorting               (1, false)
        : blend                 (true,blend.srcalpha,blend.invsrcalpha)
        : zb                    (false,false)
        : distort               (false)
        : fog                   (false)
  shader:sampler        ("s_base")       :texture  (t_base): clamp()
end
