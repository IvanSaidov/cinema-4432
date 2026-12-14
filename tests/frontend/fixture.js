'use strict';
window.addEventListener('error', event => { document.body.dataset.outcome = event.message; });
const posts = [];
let conflict = false;
let paymentTries = 0;
window.fetch = async (target, options) => {
  const url = new URL(target,'http://localhost');
  const post = options.method === 'POST';
  const params = post ? new URLSearchParams(options.body) : url.searchParams;
  const action = params.get('action');
  if (url.pathname !== '/cgi-bin/cinema.cgi' || (post && url.search)) throw new Error('URL');
  if (post) posts.push(options.body);
  const ok = data => Response.json({success:true, data, action}, {status:action === 'reserve' ? 201 : 200});
  const fail = (status,code) => Response.json({success:false,code,error:'Error'}, {status});
  if (action === 'movies') return ok([{id:1,title:'Премьера',genre:'Драма',age_rating:6}]);
  if (action === 'sessions') return ok([1,2].map(id => ({
    id, film_id:1, hall_name:'Зал А', starts_at:'2099-12-0' + id + 'T21:15:00Z',
    base_price:'550.50', available_seats:3,
  })));
  if (action === 'seats') {
    if (params.get('session_id') === '2') return fail(404,'SESSION_NOT_FOUND');
    return ok([4,5,6].map(id => ({id, row_number:1, seat_number:id,
      status:conflict && id === 4 ? 'reserved' : 'available'})));
  }
  if (action === 'reserve') {
    if (!conflict) {
      conflict = true;
      return fail(409,'SEAT_UNAVAILABLE');
    }
    return ok({id:'abc',session_id:1,status:'reserved',total_amount:110000,
      expires_at:new Date(Date.now()+360000).toISOString(),
      items:[5,6].map(seat_id => ({seat_id,price:55000}))});
  }
  if (action === 'pay') {
    if (++paymentTries === 1) throw new TypeError('Network error');
    const failed = paymentTries === 2;
    return ok({order_id:'abc',order_status:failed ? 'reserved':'paid',
      payment:{amount:110000,status:failed ? 'failed':'succeeded'},
      tickets:failed ? [] : [5,6].map(seat_id => ({id:'T'+seat_id, order_id:'abc',
        session_id:1,seat_id,price:55000,status:'issued'}))});
  }
  if (action === 'refund') return ok({order_id:'abc',ticket_id:'T5',amount:55000,ticket_status:'cancelled',order_status:'paid'});
  if (action === 'validate_ticket') return ok({id:'T6',order_id:'abc',session_id:1,seat_id:6,status:'used'});
  throw new Error(action);
};
